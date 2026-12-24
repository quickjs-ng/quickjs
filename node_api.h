// The parts of node's node_api.h that make sense outside of node.
// Buffers are Uint8Arrays.
//
// js_native_api.h and js_native_api_types.h are unmodified copies from
// node v26.12.1. Copyright Node.js contributors. MIT license.
#ifndef NODE_API_H
#define NODE_API_H

#include "js_native_api.h"

typedef napi_value (NAPI_CDECL *napi_addon_register_func)(napi_env env,
                                                          napi_value exports);

typedef struct napi_module {
    int nm_version;
    unsigned int nm_flags;
    const char *nm_filename;
    napi_addon_register_func nm_register_func;
    const char *nm_modname;
    void *nm_priv;
    void *reserved[4];
} napi_module;

typedef struct napi_node_version {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    const char *release;
} napi_node_version;

#ifdef _WIN32
#define NAPI_MODULE_EXPORT __declspec(dllexport)
#else
#define NAPI_MODULE_EXPORT __attribute__((visibility("default")))
#endif

#define NAPI_MODULE_VERSION 1
#define NAPI_MODULE_INITIALIZER napi_register_module_v1
#define NODE_API_MODULE_GET_API_VERSION node_api_module_get_api_version_v1

#define NAPI_MODULE_INIT()                                                  \
    EXTERN_C_START                                                          \
    NAPI_MODULE_EXPORT int32_t NODE_API_MODULE_GET_API_VERSION(void) {      \
        return NAPI_VERSION;                                                \
    }                                                                       \
    NAPI_MODULE_EXPORT                                                      \
    napi_value NAPI_MODULE_INITIALIZER(napi_env env, napi_value exports);   \
    EXTERN_C_END                                                            \
    napi_value NAPI_MODULE_INITIALIZER(napi_env env, napi_value exports)

#define NAPI_MODULE(modname, regfunc)                                       \
    NAPI_MODULE_INIT() { return regfunc(env, exports); }

// deprecated, use NAPI_MODULE
#define NAPI_MODULE_X(modname, regfunc, priv, flags)                        \
    NAPI_MODULE(modname, regfunc)

EXTERN_C_START

// deprecated, for addons built against old versions of node
NAPI_EXTERN void napi_module_register(napi_module *mod);

NAPI_EXTERN napi_status
napi_get_node_version(napi_env env, const napi_node_version **version);

NAPI_EXTERN napi_status napi_create_buffer(napi_env env, size_t length,
                                           void **data, napi_value *result);

NAPI_EXTERN napi_status napi_create_external_buffer(napi_env env,
                                                    size_t length, void *data,
                                                    napi_finalize finalize_cb,
                                                    void *finalize_hint,
                                                    napi_value *result);

NAPI_EXTERN napi_status napi_create_buffer_copy(napi_env env, size_t length,
                                                const void *data,
                                                void **result_data,
                                                napi_value *result);

NAPI_EXTERN napi_status napi_is_buffer(napi_env env, napi_value value,
                                       bool *result);

NAPI_EXTERN napi_status napi_get_buffer_info(napi_env env, napi_value value,
                                             void **data, size_t *length);

EXTERN_C_END

#endif // NODE_API_H
