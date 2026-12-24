-- A guard that walks between some points, and comes to look at the player when it sees it.

local Sentry = script ()

Sentry.path  = points { vec3 (-4, 0, 0), vec3 (4, 0, 0) }
Sentry.speed = range (2, 0, 10)
Sentry.sight = 7                                        -- how far it sees
Sentry.close = 1.6                                      -- it does not come nearer than this

-- What is listened to has to be asked for again when the file is saved while playing.
function Sentry:listen ()
    self:on ("picked_up", function (event)
        self.speed = self.speed + 0.5 * event.points    -- now it is in a hurry
    end)
end

function Sentry:on_create ()
    self.next   = 1
    self.player = find ("Player")                       -- looked for once, and kept
    self:listen ()
end

function Sentry:on_reload ()
    self:listen ()
end

function Sentry:sees_player ()
    if not self.player or not self.player.is_alive then return false end

    local eyes = self.transform.world_position + vec3 (0, 1, 0)
    local way  = self.player.transform.world_position + vec3 (0, 1, 0) - eyes

    local far = way:length ()

    -- A ray needs a direction: in the first frame both can still be at the same place.
    if far == 0 or far > self.sight then return false end

    -- Nothing in between: the first thing that the ray finds is the player.
    local hit = physics.raycast (eyes, way:normalized (), self.sight, { ignore = self.entity })

    return hit ~= nil and hit.entity == self.player
end

function Sentry:on_update (dt)
    local here   = self.transform.position
    local chases = self:sees_player ()
    local goal   = chases and self.player.transform.position or self.path[self.next]
    local way    = (goal - here):with_y (0)
    local left   = way:length () - (chases and self.close or 0)

    if way:length () > 0.01 then self.transform:look_at (here + way) end

    if left > 0.05 then
        self.transform:move (way:normalized () * math.min (self.speed * dt, left))
    elseif not chases then
        self.next = self.next % #self.path + 1
    end
end
