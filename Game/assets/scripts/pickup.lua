-- Something to take: it spins, and when the player touches it, it is gone.
-- It needs a trigger on the same object.

local Pickup = script ()

Pickup.points = whole (1)
Pickup.turn   = 90                                      -- degrees per second
Pickup.effect = asset ("prefab", "prefabs/orb_burst.json")
Pickup.noise  = asset ("sound", "sounds/orb.wav")

function Pickup:on_update (dt)
    self.transform:turn (vec3 (0, 1, 0), self.turn * dt)
end

function Pickup:on_trigger_enter (other)
    if other.name ~= "Player" or self.taken then return end

    self.taken = true                                   -- destroy waits for the end of the frame

    spawn (self.effect, self.transform.world_position)
    sound.play (self.noise)

    -- Whoever wants to know listens to this: the sentry does.
    publish ("picked_up", { points = self.points, by = other })

    log ("picked up:", self.points)
    self:destroy ()
end
