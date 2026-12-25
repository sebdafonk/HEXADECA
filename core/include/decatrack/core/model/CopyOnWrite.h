#pragma once

#include <memory>

namespace decatrack::model
{
    // Valeur partagée et immuable, copiée seulement quand on la modifie (copy-on-write).
    //
    // Copier un Cow ne copie qu'un pointeur : un Project entier se copie donc en quelques
    // microsecondes, ce qui rend bon marché l'historique d'undo et les snapshots publiés vers l'audio.
    //
    // Règles :
    // - Seul le thread message copie et modifie des Cow. Le thread audio lit un Project publié
    //   par pointeur const, sans jamais le copier : il ne touche pas aux compteurs de références.
    // - edit() clone la valeur si elle est partagée (historique, snapshot publié...) ; sinon elle
    //   la modifie sur place. Une valeur déjà publiée n'est donc jamais modifiée.
    // - Toutes les valeurs par défaut partagent une seule instance statique : un projet vide
    //   ne coûte presque rien en mémoire.
    template <typename T>
    class Cow
    {
    public:
        Cow() : ptr (defaultInstance()) {}
        explicit Cow (T value) : ptr (std::make_shared<const T> (std::move (value))) {}

        const T& get() const noexcept { return *ptr; }
        const T& operator*() const noexcept { return *ptr; }
        const T* operator->() const noexcept { return ptr.get(); }

        // Accès en écriture (thread message seulement).
        T& edit()
        {
            if (ptr.use_count() != 1)
                ptr = std::make_shared<const T> (*ptr);

            return const_cast<T&> (*ptr); // l'objet nous appartient en propre à ce stade
        }

        // Vrai si les deux Cow pointent sur la même instance (comparaison en O(1)).
        bool sharesWith (const Cow& other) const noexcept { return ptr == other.ptr; }

        bool isDefault() const { return ptr == defaultInstance() || *ptr == *defaultInstance(); }

        friend bool operator== (const Cow& a, const Cow& b)
        {
            return a.ptr == b.ptr || *a.ptr == *b.ptr;
        }

    private:
        static const std::shared_ptr<const T>& defaultInstance()
        {
            static const std::shared_ptr<const T> instance = std::make_shared<const T>();
            return instance;
        }

        std::shared_ptr<const T> ptr;
    };
}
