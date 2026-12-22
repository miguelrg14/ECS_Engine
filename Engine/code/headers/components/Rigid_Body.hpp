// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

namespace engine
{

    /// Hands the entity over to Physics_System: it falls, rolls, stacks and gets pushed.
    ///
    /// Its shape is the entity's Box_Collider, which must be solid (not a trigger);
    /// is_static is ignored. A simulated body must be a root entity (no parent) and
    /// should not have a Velocity: physics writes its Transform every frame. Writing
    /// the Transform yourself teleports the body and stops it.
    struct Rigid_Body
    {
        float mass         = 1.f;          // must be positive
        float friction     = 0.6f;         // multiplied by the other body's; plain colliders have 1
        float restitution  = 0.f;          // 0 = no bounce, 1 = full bounce; also multiplied

        /// Moved by its Transform (scripts, Velocity) instead of by forces: it pushes
        /// simulated bodies and nothing pushes it back.
        bool  is_kinematic = false;
    };

}
