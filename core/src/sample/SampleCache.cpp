#include <decatrack/core/sample/SampleCache.h>

#include <cwctype>
#include <future>
#include <map>
#include <mutex>
#include <new>

namespace decatrack::sample
{
    namespace
    {
        struct FileStamp
        {
            std::uintmax_t size = 0;
            std::filesystem::file_time_type time {};

            bool operator== (const FileStamp&) const = default;
        };

        struct Entry
        {
            std::weak_ptr<const SampleData> sample;
            FileStamp stamp;
        };
    }

    struct SampleCache::State
    {
        mutable std::mutex mutex;
        std::map<std::wstring, Entry> entries;
        std::map<std::wstring, std::shared_future<LoadResult>> inFlight;
        std::size_t budget = 0;
        std::size_t bytesLive = 0;
        std::size_t bytesReserved = 0;
        std::size_t decodes = 0;
        std::function<void (const std::filesystem::path&)> decodeHook;
    };

    SampleCache::SampleCache (std::size_t budgetBytes)
        : state (std::make_shared<State>())
    {
        state->budget = budgetBytes;
    }

    SampleCache::~SampleCache() = default;

    std::shared_ptr<SampleCache> SampleCache::shared()
    {
        static std::mutex mutex;
        static std::weak_ptr<SampleCache> instance;

        const std::scoped_lock lock (mutex);

        if (auto existing = instance.lock())
            return existing;

        auto created = std::make_shared<SampleCache>();
        instance = created;
        return created;
    }

    std::wstring SampleCache::keyFor (const std::filesystem::path& file)
    {
        std::error_code error;
        auto canonical = std::filesystem::weakly_canonical (file, error);

        if (error)
            canonical = std::filesystem::absolute (file, error);

        auto key = canonical.make_preferred().wstring();

       #if defined (_WIN32)
        for (auto& c : key)
            c = static_cast<wchar_t> (std::towlower (static_cast<std::wint_t> (c)));
       #endif

        return key;
    }

    SampleCache::LoadResult SampleCache::load (const std::filesystem::path& file)
    {
        LoadResult result;
        std::error_code error;
        FileStamp stamp;
        stamp.size = std::filesystem::file_size (file, error);

        if (! error)
            stamp.time = std::filesystem::last_write_time (file, error);

        if (error)
        {
            result.error = "file missing or unreadable";
            return result;
        }

        const auto key = keyFor (file);
        std::promise<LoadResult> promise;
        std::function<void (const std::filesystem::path&)> hook;

        // Ancienne version d'un fichier modifié : relâchée APRÈS le verrou (son suppresseur le prend).
        std::shared_ptr<const SampleData> stale;

        {
            std::unique_lock lock (state->mutex);

            if (auto found = state->entries.find (key); found != state->entries.end())
            {
                auto existing = found->second.sample.lock();

                if (existing != nullptr && found->second.stamp == stamp)
                {
                    result.sample = std::move (existing);
                    result.fromCache = true;
                    return result;
                }

                stale = std::move (existing);
            }

            if (auto pending = state->inFlight.find (key); pending != state->inFlight.end())
            {
                auto future = pending->second;
                lock.unlock();
                result = future.get(); // décodage du même fichier par un autre thread
                result.fromCache = true;
                return result;
            }

            state->inFlight.emplace (key, promise.get_future().share());
            hook = state->decodeHook;
        }

        // Budget : estimé d'après l'en-tête, réservé pendant le décodage.
        std::size_t reserved = 0;
        FileByteSource source (file);
        const bool opened = source.isOpen();
        const auto info = opened ? parseAudioFile (source) : AudioFileInfo {};
        source.close();

        if (! info.valid)
        {
            result.error = opened ? info.error : "file missing or unreadable";
        }
        else
        {
            const std::scoped_lock lock (state->mutex);
            reserved = SampleData::bytesFor (info.numChannelsKept(), info.numFrames);

            if (state->bytesLive + state->bytesReserved + reserved > state->budget)
            {
                result.error = "Flex sample RAM budget exceeded";
                reserved = 0;
            }
            else
            {
                state->bytesReserved += reserved;
            }
        }

        std::unique_ptr<SampleData> decoded;

        if (result.error.empty())
        {
            if (hook)
                hook (file);

            try
            {
                decoded = loadSampleData (file, result.error);
            }
            catch (const std::bad_alloc&)
            {
                result.error = "not enough memory to load the sample";
            }
        }

        {
            const std::scoped_lock lock (state->mutex);
            state->bytesReserved -= reserved;

            if (decoded != nullptr)
            {
                state->bytesLive += decoded->memoryBytes();
                ++state->decodes;

                // Le suppresseur rend la RAM au budget, sur le thread qui lâche la dernière référence.
                result.sample = std::shared_ptr<const SampleData> (decoded.release(),
                    [owner = state] (const SampleData* sample)
                    {
                        {
                            const std::scoped_lock deleterLock (owner->mutex);
                            owner->bytesLive -= sample->memoryBytes();
                        }

                        delete sample;
                    });

                state->entries[key] = Entry { result.sample, stamp };
            }

            state->inFlight.erase (key);
        }

        promise.set_value (result);
        return result;
    }

    void SampleCache::setBudgetBytes (std::size_t budgetBytes)
    {
        const std::scoped_lock lock (state->mutex);
        state->budget = budgetBytes;
    }

    std::size_t SampleCache::budgetBytes() const
    {
        const std::scoped_lock lock (state->mutex);
        return state->budget;
    }

    std::size_t SampleCache::bytesInUse() const
    {
        const std::scoped_lock lock (state->mutex);
        return state->bytesLive + state->bytesReserved;
    }

    std::size_t SampleCache::numLoaded() const
    {
        const std::scoped_lock lock (state->mutex);
        std::size_t count = 0;

        for (const auto& [key, entry] : state->entries)
            if (! entry.sample.expired())
                ++count;

        return count;
    }

    std::size_t SampleCache::numDecodes() const
    {
        const std::scoped_lock lock (state->mutex);
        return state->decodes;
    }

    void SampleCache::setDecodeHook (std::function<void (const std::filesystem::path&)> hook)
    {
        const std::scoped_lock lock (state->mutex);
        state->decodeHook = std::move (hook);
    }
}
