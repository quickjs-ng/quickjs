// like node, a NULL where an argument is required is napi_invalid_arg
#define NAPI_VERSION 10
#include <node_api.h>
#include "../common.h"

// |E| is the env, all other arguments are zero
#define REQUIRED(E) \
    X(napi_get_last_error_info(E, 0)) \
    X(napi_get_undefined(E, 0)) \
    X(napi_get_null(E, 0)) \
    X(napi_get_global(E, 0)) \
    X(napi_get_boolean(E, 0, 0)) \
    X(napi_create_object(E, 0)) \
    X(napi_create_array(E, 0)) \
    X(napi_create_array_with_length(E, 0, 0)) \
    X(napi_create_double(E, 0, 0)) \
    X(napi_create_int32(E, 0, 0)) \
    X(napi_create_uint32(E, 0, 0)) \
    X(napi_create_int64(E, 0, 0)) \
    X(napi_create_string_latin1(E, 0, 0, 0)) \
    X(napi_create_string_utf8(E, 0, 0, 0)) \
    X(napi_create_string_utf16(E, 0, 0, 0)) \
    X(node_api_create_external_string_latin1(E, 0, 0, 0, 0, 0, 0)) \
    X(node_api_create_external_string_utf16(E, 0, 0, 0, 0, 0, 0)) \
    X(node_api_create_property_key_latin1(E, 0, 0, 0)) \
    X(node_api_create_property_key_utf8(E, 0, 0, 0)) \
    X(node_api_create_property_key_utf16(E, 0, 0, 0)) \
    X(napi_create_symbol(E, 0, 0)) \
    X(node_api_symbol_for(E, 0, 0, 0)) \
    X(napi_create_function(E, 0, 0, 0, 0, 0)) \
    X(napi_create_error(E, 0, 0, 0)) \
    X(napi_create_type_error(E, 0, 0, 0)) \
    X(napi_create_range_error(E, 0, 0, 0)) \
    X(node_api_create_syntax_error(E, 0, 0, 0)) \
    X(napi_typeof(E, 0, 0)) \
    X(napi_get_value_double(E, 0, 0)) \
    X(napi_get_value_int32(E, 0, 0)) \
    X(napi_get_value_uint32(E, 0, 0)) \
    X(napi_get_value_int64(E, 0, 0)) \
    X(napi_get_value_bool(E, 0, 0)) \
    X(napi_get_value_string_latin1(E, 0, 0, 0, 0)) \
    X(napi_get_value_string_utf8(E, 0, 0, 0, 0)) \
    X(napi_get_value_string_utf16(E, 0, 0, 0, 0)) \
    X(napi_coerce_to_bool(E, 0, 0)) \
    X(napi_coerce_to_number(E, 0, 0)) \
    X(napi_coerce_to_object(E, 0, 0)) \
    X(napi_coerce_to_string(E, 0, 0)) \
    X(napi_get_prototype(E, 0, 0)) \
    X(napi_get_property_names(E, 0, 0)) \
    X(napi_set_property(E, 0, 0, 0)) \
    X(napi_has_property(E, 0, 0, 0)) \
    X(napi_get_property(E, 0, 0, 0)) \
    X(napi_delete_property(E, 0, 0, 0)) \
    X(napi_has_own_property(E, 0, 0, 0)) \
    X(napi_set_named_property(E, 0, 0, 0)) \
    X(napi_has_named_property(E, 0, 0, 0)) \
    X(napi_get_named_property(E, 0, 0, 0)) \
    X(napi_set_element(E, 0, 0, 0)) \
    X(napi_has_element(E, 0, 0, 0)) \
    X(napi_get_element(E, 0, 0, 0)) \
    X(napi_delete_element(E, 0, 0, 0)) \
    X(napi_define_properties(E, 0, 0, 0)) \
    X(napi_is_array(E, 0, 0)) \
    X(napi_get_array_length(E, 0, 0)) \
    X(napi_strict_equals(E, 0, 0, 0)) \
    X(napi_call_function(E, 0, 0, 0, 0, 0)) \
    X(napi_new_instance(E, 0, 0, 0, 0)) \
    X(napi_instanceof(E, 0, 0, 0)) \
    X(napi_get_cb_info(E, 0, 0, 0, 0, 0)) \
    X(napi_get_new_target(E, 0, 0)) \
    X(napi_define_class(E, 0, 0, 0, 0, 0, 0, 0)) \
    X(napi_wrap(E, 0, 0, 0, 0, 0)) \
    X(napi_unwrap(E, 0, 0)) \
    X(napi_remove_wrap(E, 0, 0)) \
    X(napi_create_external(E, 0, 0, 0, 0)) \
    X(napi_get_value_external(E, 0, 0)) \
    X(napi_create_reference(E, 0, 0, 0)) \
    X(napi_delete_reference(E, 0)) \
    X(napi_reference_ref(E, 0, 0)) \
    X(napi_reference_unref(E, 0, 0)) \
    X(napi_get_reference_value(E, 0, 0)) \
    X(napi_open_handle_scope(E, 0)) \
    X(napi_close_handle_scope(E, 0)) \
    X(napi_open_escapable_handle_scope(E, 0)) \
    X(napi_close_escapable_handle_scope(E, 0)) \
    X(napi_escape_handle(E, 0, 0, 0)) \
    X(napi_throw(E, 0)) \
    X(napi_is_error(E, 0, 0)) \
    X(napi_is_exception_pending(E, 0)) \
    X(napi_get_and_clear_last_exception(E, 0)) \
    X(napi_is_arraybuffer(E, 0, 0)) \
    X(napi_create_arraybuffer(E, 0, 0, 0)) \
    X(napi_create_external_arraybuffer(E, 0, 0, 0, 0, 0)) \
    X(napi_get_arraybuffer_info(E, 0, 0, 0)) \
    X(napi_is_typedarray(E, 0, 0)) \
    X(napi_create_typedarray(E, 0, 0, 0, 0, 0)) \
    X(napi_get_typedarray_info(E, 0, 0, 0, 0, 0, 0)) \
    X(napi_create_dataview(E, 0, 0, 0, 0)) \
    X(napi_is_dataview(E, 0, 0)) \
    X(napi_get_dataview_info(E, 0, 0, 0, 0, 0)) \
    X(napi_get_version(E, 0)) \
    X(napi_create_promise(E, 0, 0)) \
    X(napi_resolve_deferred(E, 0, 0)) \
    X(napi_reject_deferred(E, 0, 0)) \
    X(napi_is_promise(E, 0, 0)) \
    X(napi_run_script(E, 0, 0)) \
    X(napi_adjust_external_memory(E, 0, 0)) \
    X(napi_create_date(E, 0, 0)) \
    X(napi_is_date(E, 0, 0)) \
    X(napi_get_date_value(E, 0, 0)) \
    X(napi_add_finalizer(E, 0, 0, 0, 0, 0)) \
    X(napi_create_bigint_int64(E, 0, 0)) \
    X(napi_create_bigint_uint64(E, 0, 0)) \
    X(napi_create_bigint_words(E, 0, 0, 0, 0)) \
    X(napi_get_value_bigint_int64(E, 0, 0, 0)) \
    X(napi_get_value_bigint_uint64(E, 0, 0, 0)) \
    X(napi_get_value_bigint_words(E, 0, 0, 0, 0)) \
    X(napi_get_all_property_names(E, 0, 0, 0, 0, 0)) \
    X(napi_get_instance_data(E, 0)) \
    X(napi_detach_arraybuffer(E, 0)) \
    X(napi_is_detached_arraybuffer(E, 0, 0)) \
    X(napi_type_tag_object(E, 0, 0)) \
    X(napi_check_object_type_tag(E, 0, 0, 0)) \
    X(napi_object_freeze(E, 0)) \
    X(napi_object_seal(E, 0)) \
    X(napi_get_node_version(E, 0)) \
    X(napi_create_buffer(E, 0, 0, 0)) \
    X(napi_create_external_buffer(E, 0, 0, 0, 0, 0)) \
    X(napi_create_buffer_copy(E, 0, 0, 0, 0)) \
    X(napi_is_buffer(E, 0, 0)) \
    X(napi_get_buffer_info(E, 0, 0, 0))

// functions without required arguments, apart from the env
#define ENV_ONLY(E) \
    X(napi_throw_error(E, 0, 0)) \
    X(napi_throw_type_error(E, 0, 0)) \
    X(napi_throw_range_error(E, 0, 0)) \
    X(node_api_throw_syntax_error(E, 0, 0)) \
    X(napi_set_instance_data(E, 0, 0, 0))

#define X(call) if (napi_invalid_arg != call) return #call;

static const char *check_null_env(void)
{
    REQUIRED(NULL)
    ENV_ONLY(NULL)
    return NULL;
}

static const char *check_null_arguments(napi_env env)
{
    REQUIRED(env)
    return NULL;
}

// returns the call that didn't fail with napi_invalid_arg, if any
static napi_value check(napi_env env, napi_callback_info info)
{
    napi_value result;
    const char *s;

    s = check_null_env();
    if (!s)
        s = check_null_arguments(env);
    if (!s)
        return NULL;
    NAPI_CALL(env, napi_create_string_utf8(env, s, NAPI_AUTO_LENGTH, &result));
    return result;
}

static napi_value init(napi_env env, napi_value exports)
{
    napi_property_descriptor props[] = {
        DECLARE_NAPI_PROPERTY("check", check),
    };

    NAPI_CALL(env, napi_define_properties(env, exports, 1, props));
    return exports;
}

NAPI_MODULE(test_null, init)
