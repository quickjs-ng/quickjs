// functions from Node-API version 5 and up
#define NAPI_VERSION 10
#include <node_api.h>
#include "../common.h"
#include <stdlib.h>
#include <string.h>

#define countof(a) (sizeof(a) / sizeof(*(a)))

static napi_value create_date(napi_env env, napi_callback_info info)
{
    napi_value argv[1], result;
    size_t argc = 1;
    double d;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_value_double(env, argv[0], &d));
    NAPI_CALL(env, napi_create_date(env, d, &result));
    return result;
}

static napi_value is_date(napi_env env, napi_callback_info info)
{
    napi_value argv[1], result;
    size_t argc = 1;
    bool b;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_is_date(env, argv[0], &b));
    NAPI_CALL(env, napi_get_boolean(env, b, &result));
    return result;
}

static napi_value get_date_value(napi_env env, napi_callback_info info)
{
    napi_value argv[1], result;
    size_t argc = 1;
    double d;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_date_value(env, argv[0], &d));
    NAPI_CALL(env, napi_create_double(env, d, &result));
    return result;
}

static napi_value detach(napi_env env, napi_callback_info info)
{
    napi_value argv[1];
    size_t argc = 1;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_detach_arraybuffer(env, argv[0]));
    return NULL;
}

static napi_value is_detached(napi_env env, napi_callback_info info)
{
    napi_value argv[1], result;
    size_t argc = 1;
    bool b;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_is_detached_arraybuffer(env, argv[0], &b));
    NAPI_CALL(env, napi_get_boolean(env, b, &result));
    return result;
}

static napi_value freeze(napi_env env, napi_callback_info info)
{
    napi_value argv[1];
    size_t argc = 1;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_object_freeze(env, argv[0]));
    return argv[0];
}

static napi_value seal(napi_env env, napi_callback_info info)
{
    napi_value argv[1];
    size_t argc = 1;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_object_seal(env, argv[0]));
    return argv[0];
}

// symbolFor(description, useAutoLength)
static napi_value symbol_for(napi_env env, napi_callback_info info)
{
    napi_value argv[2], result;
    size_t argc = 2, len;
    char buf[64];
    bool b;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_value_string_utf8(env, argv[0], buf, sizeof(buf),
                                              &len));
    NAPI_CALL(env, napi_get_value_bool(env, argv[1], &b));
    if (b)
        len = NAPI_AUTO_LENGTH;
    NAPI_CALL(env, node_api_symbol_for(env, buf, len, &result));
    return result;
}

static napi_value create_syntax_error(napi_env env, napi_callback_info info)
{
    napi_value argv[2], result;
    size_t argc = 2;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, node_api_create_syntax_error(env, argv[0], argv[1],
                                                &result));
    return result;
}

static napi_value throw_syntax_error(napi_env env, napi_callback_info info)
{
    NAPI_CALL(env, node_api_throw_syntax_error(env, "ERR_BOOM", "boom"));
    return NULL;
}

static int finalized;

static void finalize(napi_env env, void *data, void *hint)
{
    finalized += (hint == &finalized);
}

// returns [string, copied, finalizer calls] for both encodings
static napi_value external_strings(napi_env env, napi_callback_info info)
{
    static char16_t s16[] = {'c', 'a', 'f', 0xE9};
    static char s8[] = "caf\xE9";
    napi_value result, v;
    bool copied;
    int i;

    NAPI_CALL(env, napi_create_array(env, &result));
    for (i = 0; i < 2; i++) {
        finalized = 0;
        copied = false;
        if (i == 0) {
            NAPI_CALL(env,
                node_api_create_external_string_latin1(env, s8, 4, finalize,
                                                       &finalized, &v,
                                                       &copied));
        } else {
            NAPI_CALL(env,
                node_api_create_external_string_utf16(env, s16, 4, finalize,
                                                      &finalized, &v,
                                                      &copied));
        }
        NAPI_CALL(env, napi_set_element(env, result, 3*i+0, v));
        NAPI_CALL(env, napi_get_boolean(env, copied, &v));
        NAPI_CALL(env, napi_set_element(env, result, 3*i+1, v));
        NAPI_CALL(env, napi_create_int32(env, finalized, &v));
        NAPI_CALL(env, napi_set_element(env, result, 3*i+2, v));
    }
    return result;
}

static napi_value property_keys(napi_env env, napi_callback_info info)
{
    static const char16_t s16[] = {'c', 'a', 'f', 0xE9};
    napi_value result, v;

    NAPI_CALL(env, napi_create_array(env, &result));
    NAPI_CALL(env, node_api_create_property_key_latin1(env, "caf\xE9", 4, &v));
    NAPI_CALL(env, napi_set_element(env, result, 0, v));
    NAPI_CALL(env, node_api_create_property_key_utf8(env, "caf\xC3\xA9",
                                                     NAPI_AUTO_LENGTH, &v));
    NAPI_CALL(env, napi_set_element(env, result, 1, v));
    NAPI_CALL(env, node_api_create_property_key_utf16(env, s16, 4, &v));
    NAPI_CALL(env, napi_set_element(env, result, 2, v));
    return result;
}

// getAllPropertyNames(object, mode, filter, conversion)
static napi_value get_all_property_names(napi_env env, napi_callback_info info)
{
    napi_value argv[4], result;
    size_t argc = 4;
    int32_t v[4];
    int i;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    for (i = 1; i < 4; i++)
        NAPI_CALL(env, napi_get_value_int32(env, argv[i], &v[i]));
    NAPI_CALL(env, napi_get_all_property_names(env, argv[0], v[1], v[2], v[3],
                                               &result));
    return result;
}

// bigintFromWords(sign, [word, ...]) where the words are BigInts
static napi_value bigint_from_words(napi_env env, napi_callback_info info)
{
    napi_value argv[2], result, v;
    size_t argc = 2;
    uint64_t words[8];
    uint32_t i, n;
    int32_t sign;
    bool b;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_value_int32(env, argv[0], &sign));
    NAPI_CALL(env, napi_get_array_length(env, argv[1], &n));
    NAPI_ASSERT(env, n <= countof(words), "too many words");
    for (i = 0; i < n; i++) {
        NAPI_CALL(env, napi_get_element(env, argv[1], i, &v));
        NAPI_CALL(env, napi_get_value_bigint_uint64(env, v, &words[i], &b));
    }
    NAPI_CALL(env, napi_create_bigint_words(env, sign, n, words, &result));
    return result;
}

// bigintToWords(value, capacity) returns [count, sign, word, ...],
// just [count] when capacity < 0
static napi_value bigint_to_words(napi_env env, napi_callback_info info)
{
    napi_value argv[2], result, v;
    size_t argc = 2, count, i;
    uint64_t words[8];
    int32_t capacity;
    int sign;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_value_int32(env, argv[1], &capacity));
    NAPI_ASSERT(env, capacity <= (int)countof(words), "too many words");
    NAPI_CALL(env, napi_create_array(env, &result));
    // canaries, words past the end must not be written
    memset(words, 0xAA, sizeof(words));
    if (capacity < 0) {
        NAPI_CALL(env, napi_get_value_bigint_words(env, argv[0], NULL, &count,
                                                   NULL));
    } else {
        count = capacity;
        NAPI_CALL(env, napi_get_value_bigint_words(env, argv[0], &sign,
                                                   &count, words));
    }
    NAPI_CALL(env, napi_create_uint32(env, count, &v));
    NAPI_CALL(env, napi_set_element(env, result, 0, v));
    if (capacity < 0)
        return result;
    NAPI_CALL(env, napi_create_int32(env, sign, &v));
    NAPI_CALL(env, napi_set_element(env, result, 1, v));
    for (i = 0; i < countof(words); i++) {
        if (i >= (size_t)capacity)
            NAPI_ASSERT(env, words[i] == 0xAAAAAAAAAAAAAAAAull, "overrun");
        if (i >= (size_t)capacity || i >= count)
            continue;
        NAPI_CALL(env, napi_create_bigint_uint64(env, words[i], &v));
        NAPI_CALL(env, napi_set_element(env, result, 2+i, v));
    }
    return result;
}

// typeTag(object, lower, upper) and checkTypeTag(object, lower, upper)
static napi_value type_tag(napi_env env, napi_callback_info info)
{
    napi_value argv[3], result;
    napi_type_tag tag;
    size_t argc = 3;
    void *check;
    bool b;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, &check));
    NAPI_CALL(env, napi_get_value_bigint_uint64(env, argv[1], &tag.lower, &b));
    NAPI_CALL(env, napi_get_value_bigint_uint64(env, argv[2], &tag.upper, &b));
    if (!check) {
        NAPI_CALL(env, napi_type_tag_object(env, argv[0], &tag));
        return NULL;
    }
    NAPI_CALL(env, napi_check_object_type_tag(env, argv[0], &tag, &b));
    NAPI_CALL(env, napi_get_boolean(env, b, &result));
    return result;
}

static int finalized_objects;

// all finalizers must have run by the time the runtime is gone
static int finalizers, finalizer_calls;

__attribute__((destructor))
static void check_finalizers(void)
{
    if (finalizers != finalizer_calls)
        abort();
}

static void finalize_object(napi_env env, void *data, void *hint)
{
    finalized_objects++;
    finalizer_calls++;
}

// wrap(object, number)
static napi_value wrap(napi_env env, napi_callback_info info)
{
    napi_value argv[2];
    size_t argc = 2;
    int32_t v;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_value_int32(env, argv[1], &v));
    NAPI_CALL(env, napi_wrap(env, argv[0], (void *)(intptr_t)v,
                             finalize_object, NULL, NULL));
    finalizers++;
    return NULL;
}

static napi_value unwrap(napi_env env, napi_callback_info info)
{
    napi_value argv[1], result;
    size_t argc = 1;
    void *data;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_unwrap(env, argv[0], &data));
    NAPI_CALL(env, napi_create_int32(env, (intptr_t)data, &result));
    return result;
}

static napi_value add_finalizer(napi_env env, napi_callback_info info)
{
    napi_value argv[1];
    size_t argc = 1;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_add_finalizer(env, argv[0], NULL, finalize_object,
                                      NULL, NULL));
    finalizers++;
    return NULL;
}

// calls a JS function, finalizers have a handle scope and can run JS
static void finalize_with_callback(napi_env env, void *data, void *hint)
{
    napi_value global, func, result;
    napi_ref ref = data;

    finalizer_calls++;
    if (napi_get_reference_value(env, ref, &func) != napi_ok)
        abort();
    if (napi_delete_reference(env, ref) != napi_ok)
        abort();
    if (napi_get_global(env, &global) != napi_ok)
        abort();
    if (napi_call_function(env, global, func, 0, NULL, &result) != napi_ok)
        abort();
}

// onFinalize(object, function)
static napi_value on_finalize(napi_env env, napi_callback_info info)
{
    napi_value argv[2];
    size_t argc = 2;
    napi_ref ref;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_create_reference(env, argv[1], 1, &ref));
    NAPI_CALL(env, napi_add_finalizer(env, argv[0], ref,
                                      finalize_with_callback, NULL, NULL));
    finalizers++;
    return NULL;
}

static void finalize_buffer(napi_env env, void *data, void *hint)
{
    finalizer_calls++;
    free(data);
}

static napi_value external_buffer(napi_env env, napi_callback_info info)
{
    napi_value result;
    void *data;

    data = malloc(16);
    NAPI_ASSERT(env, data != NULL, "out of memory");
    NAPI_CALL(env, napi_create_external_arraybuffer(env, data, 16,
                                                    finalize_buffer, NULL,
                                                    &result));
    finalizers++;
    return result;
}

static void finalize_empty_buffer(napi_env env, void *data, void *hint)
{
    if (data != NULL || hint != &finalizer_calls)
        abort();
    finalizer_calls++;
}

static napi_value empty_external_buffer(napi_env env, napi_callback_info info)
{
    napi_value result;
    napi_status status;

    status = napi_create_external_arraybuffer(env, NULL, 1,
                                              finalize_empty_buffer,
                                              &finalizer_calls, &result);
    NAPI_ASSERT(env, status == napi_invalid_arg, "missing backing store");
    NAPI_CALL(env, napi_create_external_arraybuffer(env, NULL, 0,
                                                    finalize_empty_buffer,
                                                    &finalizer_calls, &result));
    finalizers++;
    return result;
}

static napi_value finalizer_calls_(napi_env env, napi_callback_info info)
{
    napi_value result;

    NAPI_CALL(env, napi_create_int32(env, finalizer_calls, &result));
    return result;
}

static napi_value abort_(napi_env env, napi_callback_info info)
{
    abort();
}

// returns [byteLength, byteOffset]
static napi_value dataview_info(napi_env env, napi_callback_info info)
{
    napi_value argv[1], result, v;
    size_t argc = 1, length, offset;
    void *data;

    NAPI_CALL(env, napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
    NAPI_CALL(env, napi_get_dataview_info(env, argv[0], &length, &data, NULL,
                                          &offset));
    NAPI_CALL(env, napi_create_array(env, &result));
    NAPI_CALL(env, napi_create_uint32(env, length, &v));
    NAPI_CALL(env, napi_set_element(env, result, 0, v));
    NAPI_CALL(env, napi_create_uint32(env, offset, &v));
    NAPI_CALL(env, napi_set_element(env, result, 1, v));
    return result;
}

static napi_value finalized_count(napi_env env, napi_callback_info info)
{
    napi_value result;

    NAPI_CALL(env, napi_create_int32(env, finalized_objects, &result));
    return result;
}

static void free_instance_data(napi_env env, void *data, void *hint)
{
    free(data);
}

// counts the calls made through this instance of the addon
static napi_value instance_calls(napi_env env, napi_callback_info info)
{
    napi_value result;
    void *data;
    int *n;

    NAPI_CALL(env, napi_get_instance_data(env, &data));
    n = data;
    NAPI_CALL(env, napi_create_int32(env, ++*n, &result));
    return result;
}

static napi_value init(napi_env env, napi_value exports)
{
    napi_property_descriptor props[] = {
        DECLARE_NAPI_PROPERTY("createDate", create_date),
        DECLARE_NAPI_PROPERTY("isDate", is_date),
        DECLARE_NAPI_PROPERTY("getDateValue", get_date_value),
        DECLARE_NAPI_PROPERTY("detach", detach),
        DECLARE_NAPI_PROPERTY("isDetached", is_detached),
        DECLARE_NAPI_PROPERTY("freeze", freeze),
        DECLARE_NAPI_PROPERTY("seal", seal),
        DECLARE_NAPI_PROPERTY("symbolFor", symbol_for),
        DECLARE_NAPI_PROPERTY("createSyntaxError", create_syntax_error),
        DECLARE_NAPI_PROPERTY("throwSyntaxError", throw_syntax_error),
        DECLARE_NAPI_PROPERTY("externalStrings", external_strings),
        DECLARE_NAPI_PROPERTY("propertyKeys", property_keys),
        DECLARE_NAPI_PROPERTY("getAllPropertyNames", get_all_property_names),
        DECLARE_NAPI_PROPERTY("bigintFromWords", bigint_from_words),
        DECLARE_NAPI_PROPERTY("bigintToWords", bigint_to_words),
        { "typeTag", 0, type_tag, 0, 0, 0, napi_default, NULL },
        { "checkTypeTag", 0, type_tag, 0, 0, 0, napi_default, props },
        DECLARE_NAPI_PROPERTY("wrap", wrap),
        DECLARE_NAPI_PROPERTY("unwrap", unwrap),
        DECLARE_NAPI_PROPERTY("addFinalizer", add_finalizer),
        DECLARE_NAPI_PROPERTY("finalizedCount", finalized_count),
        DECLARE_NAPI_PROPERTY("onFinalize", on_finalize),
        DECLARE_NAPI_PROPERTY("externalBuffer", external_buffer),
        DECLARE_NAPI_PROPERTY("emptyExternalBuffer", empty_external_buffer),
        DECLARE_NAPI_PROPERTY("finalizerCalls", finalizer_calls_),
        DECLARE_NAPI_PROPERTY("abort", abort_),
        DECLARE_NAPI_PROPERTY("dataviewInfo", dataview_info),
        DECLARE_NAPI_PROPERTY("instanceCalls", instance_calls),
    };
    int *n;

    n = calloc(1, sizeof(*n));
    NAPI_ASSERT(env, n != NULL, "out of memory");
    NAPI_CALL(env, napi_set_instance_data(env, n, free_instance_data, NULL));
    NAPI_CALL(env, napi_define_properties(env, exports, countof(props),
                                          props));
    return exports;
}

NAPI_MODULE(test_api, init)
