local ws281x = require("ws281x")

local strip = ws281x.new({
    count = 8,
    gpio = 18,
    dma = 10,
    brightness = 64,
    strip_type = "GRB",
})

-- Run the test and capture any Lua error so we can still close the strip.
local ok, err = pcall(function()
    strip:set(1, 255, 0, 0)
    strip:render()

    -- Brief pause so the LED change is visible.
    os.execute("sleep 1")

    strip:clear()
    strip:render()
end)

strip:close()

if not ok then
    error(err)
end

print("ws281x smoke test passed")
