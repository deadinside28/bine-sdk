-- bine mods SDK example (docs/mods/lua.md). hook() runs before the game function; args holds
-- the first six integer arguments (read-only). log() writes to the game log and <mods>/lua.log.
require_api(1)

local calls = 0
local last = now_ms()

log("loaded, mods API", bine.api_version)

hook("analog_getter", function(args)
    calls = calls + 1
    local now = now_ms()
    if now - last >= 5000 then
        log("analog_getter calls in", now - last, "ms:", calls)
        calls, last = 0, now
    end
end)
