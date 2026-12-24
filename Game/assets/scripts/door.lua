-- A door that sinks into the floor while the player is next to it.
-- The script is on a trigger around the door, and the field "door" says which object to move.

local Door = script ()

Door.door    = object ()                                -- chosen in the inspector
Door.opening = vec3 (0, -2.15, 0)                         -- how far it goes to open
Door.seconds = range (0.6, 0.1, 5)                      -- how long that takes
Door.noise   = asset ("sound", "sounds/knock.wav")

function Door:on_create ()
    self.closed = self.door.transform.position
    self.open   = 0                                     -- 0 closed, 1 open
    self.wanted = 0
end

function Door:on_trigger_enter (other)
    if other.name ~= "Player" then return end

    self.wanted = 1
    sound.play_at (self.noise, self.transform.world_position)
end

function Door:on_trigger_exit (other)
    if other.name == "Player" then self.wanted = 0 end
end

function Door:on_update (dt)
    -- A step towards what is wanted, never past it.
    local step = dt / self.seconds

    self.open = self.open + math.clamp (self.wanted - self.open, -step, step)
    self.door.transform.position = self.closed + self.opening * self.open
end
