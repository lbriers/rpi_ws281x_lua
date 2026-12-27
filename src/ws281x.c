#include <limits.h>
#include <string.h>

#include <lua.h>
#include <lauxlib.h>
#include "ws2811.h"

#define STRIP_METATABLE "ws281x.strip"
#define MAX_LED_COUNT 100000

typedef struct {
    ws2811_t ws;
    int initialized;
    int closed;
    int led_count;
} Strip;

static Strip *check_strip(lua_State *L, int index)
{
    return (Strip *)luaL_checkudata(L, index, STRIP_METATABLE);
}

static Strip *check_open_strip(lua_State *L, int index)
{
    Strip *strip = check_strip(L, index);

    if (strip->closed || !strip->initialized) {
        luaL_error(L, "strip is closed");
    }

    return strip;
}

static lua_Integer check_integer_field(
    lua_State *L,
    int table_index,
    const char *field,
    lua_Integer default_value)
{
    lua_Integer value;

    lua_getfield(L, table_index, field);

    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return default_value;
    }

    value = luaL_checkinteger(L, -1);
    lua_pop(L, 1);
    return value;
}

static int get_strip_type(lua_State *L, int table_index)
{
    const char *name;

    lua_getfield(L, table_index, "strip_type");

    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return WS2811_STRIP_GRB;
    }

    name = luaL_checkstring(L, -1);

    if (strcmp(name, "RGB") == 0) {
        lua_pop(L, 1);
        return WS2811_STRIP_RGB;
    } else if (strcmp(name, "RBG") == 0) {
        lua_pop(L, 1);
        return WS2811_STRIP_RBG;
    } else if (strcmp(name, "GRB") == 0) {
        lua_pop(L, 1);
        return WS2811_STRIP_GRB;
    } else if (strcmp(name, "GBR") == 0) {
        lua_pop(L, 1);
        return WS2811_STRIP_GBR;
    } else if (strcmp(name, "BRG") == 0) {
        lua_pop(L, 1);
        return WS2811_STRIP_BRG;
    } else if (strcmp(name, "BGR") == 0) {
        lua_pop(L, 1);
        return WS2811_STRIP_BGR;
    }

    luaL_error(L, "unsupported strip_type (use RGB, RBG, GRB, GBR, BRG, or BGR)");
    return WS2811_STRIP_GRB; /* Unreachable; keeps some compilers happy. */
}

static void strip_cleanup(Strip *strip)
{
    if (strip->initialized) {
        ws2811_fini(&strip->ws);
        strip->initialized = 0;
    }

    strip->closed = 1;
}

static int l_strip_new(lua_State *L)
{
    lua_Integer count;
    lua_Integer gpio;
    lua_Integer dma;
    lua_Integer brightness;
    lua_Integer freq;
    int strip_type;
    Strip *strip;
    ws2811_return_t result;

    luaL_checktype(L, 1, LUA_TTABLE);

    count = check_integer_field(L, 1, "count", 0);
    gpio = check_integer_field(L, 1, "gpio", 18);
    dma = check_integer_field(L, 1, "dma", 10);
    brightness = check_integer_field(L, 1, "brightness", 255);
    freq = check_integer_field(L, 1, "freq", WS2811_TARGET_FREQ);
    strip_type = get_strip_type(L, 1);

    if (count < 1 || count > MAX_LED_COUNT) {
        return luaL_error(L, "count must be between 1 and %d", MAX_LED_COUNT);
    }
    if (gpio < 1 || gpio > INT_MAX) {
        return luaL_error(L, "gpio must be a positive integer");
    }
    if (dma < 0 || dma > INT_MAX) {
        return luaL_error(L, "dma must be a non-negative integer");
    }
    if (brightness < 0 || brightness > 255) {
        return luaL_error(L, "brightness must be between 0 and 255");
    }
    if (freq < 1 || freq > UINT_MAX) {
        return luaL_error(L, "freq must be a positive integer");
    }

    strip = (Strip *)lua_newuserdata(L, sizeof(*strip));
    memset(strip, 0, sizeof(*strip));

    luaL_getmetatable(L, STRIP_METATABLE);
    lua_setmetatable(L, -2);

    strip->led_count = (int)count;

    strip->ws.freq = (uint32_t)freq;
    strip->ws.dmanum = (int)dma;

    strip->ws.channel[0].gpionum = (int)gpio;
    strip->ws.channel[0].invert = 0;
    strip->ws.channel[0].count = (int)count;
    strip->ws.channel[0].strip_type = strip_type;
    strip->ws.channel[0].brightness = (uint8_t)brightness;

    result = ws2811_init(&strip->ws);

    if (result != WS2811_SUCCESS) {
        const char *message = ws2811_get_return_t_str(result);

        /*
         * The upstream library may have allocated part of its state before
         * reporting an initialization error. Finalize that partial state.
         */
        ws2811_fini(&strip->ws);
        strip->closed = 1;

        return luaL_error(L, "ws2811_init failed: %s",
                          message ? message : "unknown error");
    }

    strip->initialized = 1;
    return 1; /* Return the userdata. */
}

static int l_strip_set(lua_State *L)
{
    Strip *strip = check_open_strip(L, 1);
    lua_Integer index = luaL_checkinteger(L, 2);
    lua_Integer red = luaL_checkinteger(L, 3);
    lua_Integer green = luaL_checkinteger(L, 4);
    lua_Integer blue = luaL_checkinteger(L, 5);

    if (index < 1 || index > strip->led_count) {
        return luaL_error(L, "LED index must be between 1 and %d",
                          strip->led_count);
    }

    if (red < 0 || red > 255 ||
        green < 0 || green > 255 ||
        blue < 0 || blue > 255) {
        return luaL_error(L, "color components must be between 0 and 255");
    }

    strip->ws.channel[0].leds[index - 1] =
        ((ws2811_led_t)red << 16) |
        ((ws2811_led_t)green << 8) |
        (ws2811_led_t)blue;

    return 0;
}

static int l_strip_render(lua_State *L)
{
    Strip *strip = check_open_strip(L, 1);
    ws2811_return_t result = ws2811_render(&strip->ws);

    if (result != WS2811_SUCCESS) {
        const char *message = ws2811_get_return_t_str(result);
        return luaL_error(L, "ws2811_render failed: %s",
                          message ? message : "unknown error");
    }

    return 0;
}

static int l_strip_clear(lua_State *L)
{
    Strip *strip = check_open_strip(L, 1);
    int i;

    for (i = 0; i < strip->led_count; i++) {
        strip->ws.channel[0].leds[i] = 0;
    }

    return 0; /* Buffer only; caller chooses when to render. */
}

static int l_strip_close(lua_State *L)
{
    Strip *strip = check_strip(L, 1);
    strip_cleanup(strip);
    return 0;
}

static int l_strip_gc(lua_State *L)
{
    Strip *strip = check_strip(L, 1);
    strip_cleanup(strip);
    return 0;
}

static const luaL_Reg strip_methods[] = {
    {"set",     l_strip_set},
    {"render",  l_strip_render},
    {"clear",   l_strip_clear},
    {"close",   l_strip_close},
    {NULL, NULL}
};

static const luaL_Reg module_functions[] = {
    {"new", l_strip_new},
    {NULL, NULL}
};

int luaopen_ws281x(lua_State *L)
{
    luaL_newmetatable(L, STRIP_METATABLE);

    /* Methods are found through strip's metatable __index field. */
    lua_pushvalue(L, -1);
    lua_setfield(L, -2, "__index");

    luaL_setfuncs(L, strip_methods, 0);

    lua_pushcfunction(L, l_strip_gc);
    lua_setfield(L, -2, "__gc");

    lua_pop(L, 1); /* Pop the metatable. */

    luaL_newlib(L, module_functions);
    return 1;
}
