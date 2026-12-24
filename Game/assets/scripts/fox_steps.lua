-- The footsteps of the fox: the clips mark the moment in which each paw touches the ground.

local Fox_Steps = script ()

Fox_Steps.volume = range (0.12, 0, 1)
Fox_Steps.pitch  = range (1.7, 0.5, 2)

function Fox_Steps:on_animation_event (name)
    if name ~= "step" then return end

    local place = self.transform.world_position

    sound.play_at ("sounds/land.wav", place, self.volume, self.pitch)

    -- Running raises dust.
    if animation.get (self.entity, "speed") > 4.5 then spawn ("prefabs/dust.json", place) end
end
