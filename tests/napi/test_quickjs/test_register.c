// registers itself like addons built against old versions of node
#include <node_api.h>
#include "../common.h"

static napi_value init(napi_env env, napi_value exports)
{
    napi_value v;

    NAPI_CALL(env, napi_create_int32(env, 42, &v));
    NAPI_CALL(env, napi_set_named_property(env, exports, "answer", v));
    return exports;
}

static napi_module mod = {
    .nm_version = NAPI_MODULE_VERSION,
    .nm_register_func = init,
};

__attribute__((constructor))
static void reg(void)
{
    napi_module_register(&mod);
}
