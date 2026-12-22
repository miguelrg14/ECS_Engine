// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>
#include <memory>
#include <vector>

/// Stacks crates with a Rigid_Body on the entity's position, for the player to knock
/// down. Each floor is two crates twice as long as wide, turned 90 degrees from the
/// floor below, so they hold each other. R stacks them again, together with the new round.
class Crate_Tower final : public engine::Script
{
    int   floors;
    float size;                 // width and height of a crate

    std::shared_ptr< engine::Mesh     > mesh;
    std::shared_ptr< engine::Material > light_material;
    std::shared_ptr< engine::Material > dark_material;

    std::vector< engine::Entity > crates;

public:

    Crate_Tower (int given_floors, float given_size)
    :
        floors(given_floors),
        size  (given_size  )
    {
    }

    void on_create () override
    {
        mesh           = resources ()->mesh ("cube");
        light_material = make_material ({ 1.00f, 0.80f, 0.50f });
        dark_material  = make_material ({ 0.85f, 0.50f, 0.30f });

        build ();
    }

    void on_update (float ) override
    {
        if (input ().was_key_pressed (SDL_SCANCODE_R)) build ();
    }

private:

    std::shared_ptr< engine::Material > make_material (const glm::vec3 & color) const
    {
        auto material    = std::make_shared< engine::Material >();
        material->shader = resources ()->shader  ("lit");
        material->albedo = resources ()->texture ("textures/wood.png");
        material->color  = color;
        return material;
    }

    void build ()
    {
        engine::Registry & world = registry ();

        for (engine::Entity crate : crates) if (world.valid (crate)) world.destroy (crate);
        crates.clear ();

        const glm::vec3 base = get< engine::Transform >().position;

        for (int floor = 0; floor < floors; ++floor)
        for (int half  = 0; half  < 2;      ++half)
        {
            const bool  along_x = floor % 2 == 0;
            const float aside   = float(half) - 0.5f;

            const engine::Entity crate = world.create ();

            world.add< engine::Name          >(crate, "Tower crate");
            world.add< engine::Mesh_Renderer >(crate, mesh, (floor / 2 + half) % 2 ? dark_material : light_material);
            world.add< engine::Box_Collider  >(crate);
            world.add< engine::Rigid_Body    >(crate);

            engine::Transform & transform = world.add< engine::Transform >(crate);
            transform.position = base + size * glm::vec3(along_x ? 0.f : aside, float(floor) + 0.5f, along_x ? aside : 0.f);
            transform.scale    = size * glm::vec3(along_x ? 2.f : 1.f, 1.f, along_x ? 1.f : 2.f);

            crates.push_back (crate);
        }
    }
};
