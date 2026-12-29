/* QuickJS VM opcode handlers - included by quickjs.c */

        OP_HANDLER(push_i32)
            *sp++ = js_int32(get_u32(pc));
            pc += 4;
        OP_END
        OP_HANDLER(push_bigint_i32)
            *sp++ = __JS_NewShortBigInt(ctx, (int)get_u32(pc));
            pc += 4;
        OP_END
        OP_HANDLER(push_const)
            *sp++ = js_dup(b->cpool[get_u32(pc)]);
            pc += 4;
        OP_END
#define OP_PUSH_INT(name, val) \
        OP_HANDLER(name) \
            *sp++ = js_int32(val); \
        OP_END
        OP_PUSH_INT(push_minus1, -1)
        OP_PUSH_INT(push_0, 0)
        OP_PUSH_INT(push_1, 1)
        OP_PUSH_INT(push_2, 2)
        OP_PUSH_INT(push_3, 3)
        OP_PUSH_INT(push_4, 4)
        OP_PUSH_INT(push_5, 5)
        OP_PUSH_INT(push_6, 6)
        OP_PUSH_INT(push_7, 7)
#undef OP_PUSH_INT
        OP_HANDLER(push_i8)
            *sp++ = js_int32(get_i8(pc));
            pc += 1;
        OP_END
        OP_HANDLER(push_i16)
            *sp++ = js_int32(get_i16(pc));
            pc += 2;
        OP_END
        OP_HANDLER(push_const8)
            *sp++ = js_dup(b->cpool[*pc++]);
        OP_END
        OP_HANDLER(fclosure8)
            *sp++ = js_closure(ctx, js_dup(b->cpool[*pc++]), OP_VAR_REFS, sf);
            if (unlikely(JS_IsException(sp[-1])))
                OP_EXCEPTION();
        OP_END
        OP_HANDLER(push_empty_string)
            *sp++ = js_empty_string(ctx->rt);
        OP_END
        OP_HANDLER(get_length)
            {
                JSValue val, obj;
                JSAtom atom;
                JSObject *p;
                JSProperty *pr;
                JSShapeProperty *prs;

                atom = JS_ATOM_length;

                obj = sp[-1];
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    p = JS_VALUE_GET_OBJ(obj);
                    for(;;) {
                        prs = find_own_property(&pr, p, atom);
                        if (prs) {
                            /* found */
                            if (unlikely(prs->flags & JS_PROP_TMASK))
                                goto get_length_slow_path;
                            val = js_dup(pr->u.value);
                            break;
                        }
                        if (unlikely(p->is_exotic)) {
                            obj = JS_MKPTR(JS_TAG_OBJECT, p);
                            goto get_length_slow_path;
                        }
                        p = p->shape->proto;
                        if (!p) {
                            val = JS_UNDEFINED;
                            break;
                        }
                    }
                } else {
                get_length_slow_path:
                    sf->cur_pc = pc;
                    val = JS_GetPropertyInternal(ctx, obj, atom, sp[-1], false);
                    if (unlikely(JS_IsException(val)))
                        OP_EXCEPTION();
                }
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = val;
            }
        OP_END
        OP_HANDLER(push_atom_value)
            *sp++ = JS_AtomToValue(ctx, get_u32(pc));
            pc += 4;
        OP_END
        OP_HANDLER(undefined)
            *sp++ = JS_UNDEFINED;
        OP_END
        OP_HANDLER(null)
            *sp++ = JS_NULL;
        OP_END
        OP_HANDLER(push_this)
            /* OP_push_this is only called at the start of a function */
            {
                JSValue val;
                if (!b->is_strict_mode) {
                    uint32_t tag = JS_VALUE_GET_TAG(OP_THIS_OBJ);
                    if (likely(tag == JS_TAG_OBJECT))
                        goto normal_this;
                    if (tag == JS_TAG_NULL || tag == JS_TAG_UNDEFINED) {
                        val = js_dup(ctx->global_obj);
                    } else {
                        val = JS_ToObject(ctx, OP_THIS_OBJ);
                        if (JS_IsException(val))
                            OP_EXCEPTION();
                    }
                } else {
                normal_this:
                    val = js_dup(OP_THIS_OBJ);
                }
                *sp++ = val;
            }
        OP_END
        OP_HANDLER(push_false)
            *sp++ = JS_FALSE;
        OP_END
        OP_HANDLER(push_true)
            *sp++ = JS_TRUE;
        OP_END
        OP_HANDLER(object)
            *sp++ = JS_NewObject(ctx);
            if (unlikely(JS_IsException(sp[-1])))
                OP_EXCEPTION();
        OP_END
        OP_HANDLER(special_object)
            {
                int arg = *pc++;
                switch(arg) {
                case OP_SPECIAL_OBJECT_ARGUMENTS:
                    *sp++ = js_build_arguments(ctx, OP_ARGC, OP_ARGV);
                    if (unlikely(JS_IsException(sp[-1])))
                        OP_EXCEPTION();
                    break;
                case OP_SPECIAL_OBJECT_MAPPED_ARGUMENTS:
                    *sp++ = js_build_mapped_arguments(ctx, OP_ARGC, OP_ARGV,
                                                      sf, min_int(OP_ARGC, b->arg_count));
                    if (unlikely(JS_IsException(sp[-1])))
                        OP_EXCEPTION();
                    break;
                case OP_SPECIAL_OBJECT_THIS_FUNC:
                    *sp++ = js_dup(sf->cur_func);
                    break;
                case OP_SPECIAL_OBJECT_NEW_TARGET:
                    *sp++ = js_dup(OP_NEW_TARGET);
                    break;
                case OP_SPECIAL_OBJECT_HOME_OBJECT:
                    {
                        JSObject *p1;
                        p1 = JS_VALUE_GET_OBJ(sf->cur_func)->u.func.home_object;
                        if (unlikely(!p1))
                            *sp++ = JS_UNDEFINED;
                        else
                            *sp++ = js_dup(JS_MKPTR(JS_TAG_OBJECT, p1));
                    }
                    break;
                case OP_SPECIAL_OBJECT_VAR_OBJECT:
                    *sp++ = JS_NewObjectProto(ctx, JS_NULL);
                    if (unlikely(JS_IsException(sp[-1])))
                        OP_EXCEPTION();
                    break;
                case OP_SPECIAL_OBJECT_IMPORT_META:
                    *sp++ = js_import_meta(ctx);
                    if (unlikely(JS_IsException(sp[-1])))
                        OP_EXCEPTION();
                    break;
                case OP_SPECIAL_OBJECT_NULL_PROTO:
                    *sp++ = JS_NewObjectProtoClass(ctx, JS_NULL, JS_CLASS_OBJECT);
                    if (unlikely(JS_IsException(sp[-1])))
                        OP_EXCEPTION();
                    break;
                default:
                    abort();
                }
            }
        OP_END
        OP_HANDLER(rest)
            {
                int i, n, first = get_u16(pc);
                pc += 2;
                i = min_int(first, OP_ARGC);
                n = OP_ARGC - i;
                *sp++ = js_create_array(ctx, n, n ? &OP_ARGV[i] : NULL);
                if (unlikely(JS_IsException(sp[-1])))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(drop)
            JS_FreeValue(ctx, sp[-1]);
            sp--;
        OP_END
        OP_HANDLER(nip)
            JS_FreeValue(ctx, sp[-2]);
            sp[-2] = sp[-1];
            sp--;
        OP_END
        OP_HANDLER(nip1) /* a b c -> b c */
            JS_FreeValue(ctx, sp[-3]);
            sp[-3] = sp[-2];
            sp[-2] = sp[-1];
            sp--;
        OP_END
        OP_HANDLER(dup)
            sp[0] = js_dup(sp[-1]);
            sp++;
        OP_END
        OP_HANDLER(dup2) /* a b -> a b a b */
            sp[0] = js_dup(sp[-2]);
            sp[1] = js_dup(sp[-1]);
            sp += 2;
        OP_END
        OP_HANDLER(dup3) /* a b c -> a b c a b c */
            sp[0] = js_dup(sp[-3]);
            sp[1] = js_dup(sp[-2]);
            sp[2] = js_dup(sp[-1]);
            sp += 3;
        OP_END
        OP_HANDLER(dup1) /* a b -> a a b */
            sp[0] = sp[-1];
            sp[-1] = js_dup(sp[-2]);
            sp++;
        OP_END
        OP_HANDLER(insert2) /* obj a -> a obj a (dup_x1) */
            sp[0] = sp[-1];
            sp[-1] = sp[-2];
            sp[-2] = js_dup(sp[0]);
            sp++;
        OP_END
        OP_HANDLER(insert3) /* obj prop a -> a obj prop a (dup_x2) */
            sp[0] = sp[-1];
            sp[-1] = sp[-2];
            sp[-2] = sp[-3];
            sp[-3] = js_dup(sp[0]);
            sp++;
        OP_END
        OP_HANDLER(insert4) /* this obj prop a -> a this obj prop a */
            sp[0] = sp[-1];
            sp[-1] = sp[-2];
            sp[-2] = sp[-3];
            sp[-3] = sp[-4];
            sp[-4] = js_dup(sp[0]);
            sp++;
        OP_END
        OP_HANDLER(perm3) /* obj a b -> a obj b (213) */
            {
                JSValue tmp;
                tmp = sp[-2];
                sp[-2] = sp[-3];
                sp[-3] = tmp;
            }
        OP_END
        OP_HANDLER(rot3l) /* x a b -> a b x (231) */
            {
                JSValue tmp;
                tmp = sp[-3];
                sp[-3] = sp[-2];
                sp[-2] = sp[-1];
                sp[-1] = tmp;
            }
        OP_END
        OP_HANDLER(rot4l) /* x a b c -> a b c x */
            {
                JSValue tmp;
                tmp = sp[-4];
                sp[-4] = sp[-3];
                sp[-3] = sp[-2];
                sp[-2] = sp[-1];
                sp[-1] = tmp;
            }
        OP_END
        OP_HANDLER(rot5l) /* x a b c d -> a b c d x */
            {
                JSValue tmp;
                tmp = sp[-5];
                sp[-5] = sp[-4];
                sp[-4] = sp[-3];
                sp[-3] = sp[-2];
                sp[-2] = sp[-1];
                sp[-1] = tmp;
            }
        OP_END
        OP_HANDLER(rot3r) /* a b x -> x a b (312) */
            {
                JSValue tmp;
                tmp = sp[-1];
                sp[-1] = sp[-2];
                sp[-2] = sp[-3];
                sp[-3] = tmp;
            }
        OP_END
        OP_HANDLER(perm4) /* obj prop a b -> a obj prop b */
            {
                JSValue tmp;
                tmp = sp[-2];
                sp[-2] = sp[-3];
                sp[-3] = sp[-4];
                sp[-4] = tmp;
            }
        OP_END
        OP_HANDLER(perm5) /* this obj prop a b -> a this obj prop b */
            {
                JSValue tmp;
                tmp = sp[-2];
                sp[-2] = sp[-3];
                sp[-3] = sp[-4];
                sp[-4] = sp[-5];
                sp[-5] = tmp;
            }
        OP_END
        OP_HANDLER(swap) /* a b -> b a */
            {
                JSValue tmp;
                tmp = sp[-2];
                sp[-2] = sp[-1];
                sp[-1] = tmp;
            }
        OP_END
        OP_HANDLER(swap2) /* a b c d -> c d a b */
            {
                JSValue tmp1, tmp2;
                tmp1 = sp[-4];
                tmp2 = sp[-3];
                sp[-4] = sp[-2];
                sp[-3] = sp[-1];
                sp[-2] = tmp1;
                sp[-1] = tmp2;
            }
        OP_END

        OP_HANDLER(fclosure)
            {
                JSValue bfunc = js_dup(b->cpool[get_u32(pc)]);
                pc += 4;
                *sp++ = js_closure(ctx, bfunc, OP_VAR_REFS, sf);
                if (unlikely(JS_IsException(sp[-1])))
                    OP_EXCEPTION();
            }
        OP_END
#define OP_CALL_FIXED(name, fixed_argc) \
        OP_HANDLER(name) \
            { \
                JSValue *call_argv = sp - (fixed_argc); \
                sf->cur_pc = pc; \
                OP_TRY_INLINE_CALL(call_argv[-1], JS_UNDEFINED, (fixed_argc), call_argv, 1, 0, 0); \
                JSValue call_ret = JS_CallInternal(ctx, call_argv[-1], JS_UNDEFINED, \
                                          JS_UNDEFINED, (fixed_argc), \
                                          vc(call_argv), 0); \
                if (unlikely(JS_IsException(call_ret))) \
                    OP_EXCEPTION(); \
                for(int i = -1; i < (fixed_argc); i++) \
                    JS_FreeValue(ctx, call_argv[i]); \
                sp -= (fixed_argc) + 1; \
                *sp++ = call_ret; \
            } \
        OP_END
        OP_CALL_FIXED(call0, 0)
        OP_CALL_FIXED(call1, 1)
        OP_CALL_FIXED(call2, 2)
        OP_CALL_FIXED(call3, 3)
#undef OP_CALL_FIXED

#define OP_CALL_VAR(name, is_tail) \
        OP_HANDLER(name) \
            { \
                int call_argc = get_u16(pc); \
                JSValue *call_argv = sp - call_argc; \
                pc += 2; \
                sf->cur_pc = pc; \
                OP_TRY_INLINE_CALL(call_argv[-1], JS_UNDEFINED, call_argc, call_argv, 1, (is_tail), 2); \
                JSValue call_ret = JS_CallInternal(ctx, call_argv[-1], JS_UNDEFINED, \
                                          JS_UNDEFINED, call_argc, \
                                          vc(call_argv), 0); \
                if (unlikely(JS_IsException(call_ret))) \
                    OP_EXCEPTION(); \
                if (is_tail) \
                    OP_RETURN(call_ret); \
                for(int i = -1; i < call_argc; i++) \
                    JS_FreeValue(ctx, call_argv[i]); \
                sp -= call_argc + 1; \
                *sp++ = call_ret; \
            } \
        OP_END
        OP_CALL_VAR(call, 0)
        OP_CALL_VAR(tail_call, 1)
#undef OP_CALL_VAR

        OP_HANDLER(call_constructor)
            {
                int call_argc = get_u16(pc);
                JSValue *call_argv;
                JSValue ret_val;
                int i;
                pc += 2;
                call_argv = sp - call_argc;
                sf->cur_pc = pc;
                ret_val = JS_CallConstructorInternal(ctx, call_argv[-2],
                                                     call_argv[-1], call_argc,
                                                     vc(call_argv), 0);
                if (unlikely(JS_IsException(ret_val)))
                    OP_EXCEPTION();
                for(i = -2; i < call_argc; i++)
                    JS_FreeValue(ctx, call_argv[i]);
                sp -= call_argc + 2;
                *sp++ = ret_val;
            }
        OP_END

#define OP_CALL_METHOD_DEF(name, is_tail) \
        OP_HANDLER(name) \
            { \
                int call_argc = get_u16(pc); \
                JSValue *call_argv = sp - call_argc; \
                pc += 2; \
                sf->cur_pc = pc; \
                OP_TRY_INLINE_CALL(call_argv[-1], call_argv[-2], call_argc, call_argv, 2, (is_tail), 2); \
                JSValue call_ret = JS_CallInternal(ctx, call_argv[-1], call_argv[-2], \
                                          JS_UNDEFINED, call_argc, \
                                          vc(call_argv), 0); \
                if (unlikely(JS_IsException(call_ret))) \
                    OP_EXCEPTION(); \
                if (is_tail) \
                    OP_RETURN(call_ret); \
                for(int i = -2; i < call_argc; i++) \
                    JS_FreeValue(ctx, call_argv[i]); \
                sp -= call_argc + 2; \
                *sp++ = call_ret; \
            } \
        OP_END
        OP_CALL_METHOD_DEF(call_method, 0)
        OP_CALL_METHOD_DEF(tail_call_method, 1)
#undef OP_CALL_METHOD_DEF
        OP_HANDLER(array_from)
            {
                int call_argc = get_u16(pc);
                JSValue *call_argv;
                JSValue ret_val;
                pc += 2;
                call_argv = sp - call_argc;
                ret_val = JS_NewArrayFrom(ctx, call_argc, call_argv);
                sp -= call_argc;
                if (unlikely(JS_IsException(ret_val)))
                    OP_EXCEPTION();
                *sp++ = ret_val;
            }
        OP_END

        OP_HANDLER(apply)
            {
                int magic = get_u16(pc);
                JSValue ret_val;
                pc += 2;
                sf->cur_pc = pc;

                ret_val = js_function_apply(ctx, sp[-3], 2, vc(&sp[-2]), magic);
                if (unlikely(JS_IsException(ret_val)))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-3]);
                JS_FreeValue(ctx, sp[-2]);
                JS_FreeValue(ctx, sp[-1]);
                sp -= 3;
                *sp++ = ret_val;
            }
        OP_END
        OP_HANDLER(return)
            OP_RETURN(*--sp);
        OP_END_NORET
        OP_HANDLER(return_undef)
            OP_RETURN(JS_UNDEFINED);
        OP_END_NORET

        OP_HANDLER(check_ctor_return)
            /* return true if 'this' should be returned */
            if (!JS_IsObject(sp[-1])) {
                if (!JS_IsUndefined(sp[-1])) {
                    JS_ThrowTypeError(OP_CALLER_CTX, "derived class constructor must return an object or undefined");
                    OP_EXCEPTION();
                }
                sp[0] = JS_TRUE;
            } else {
                sp[0] = JS_FALSE;
            }
            sp++;
        OP_END
        OP_HANDLER(check_ctor)
            if (JS_IsUndefined(OP_NEW_TARGET)) {
                JS_ThrowTypeError(ctx, "class constructors must be invoked with 'new'");
                OP_EXCEPTION();
            }
        OP_END
        OP_HANDLER(init_ctor)
            {
                JSValue super, ret;
                sf->cur_pc = pc;
                if (JS_IsUndefined(OP_NEW_TARGET)) {
                    JS_ThrowTypeError(ctx, "class constructors must be invoked with 'new'");
                    OP_EXCEPTION();
                }
                super = JS_GetPrototype(ctx, sf->cur_func);
                if (JS_IsException(super))
                    OP_EXCEPTION();
                ret = JS_CallConstructor2(ctx, super, OP_NEW_TARGET, OP_ARGC, OP_ARGV);
                JS_FreeValue(ctx, super);
                if (JS_IsException(ret))
                    OP_EXCEPTION();
                *sp++ = ret;
            }
        OP_END
        OP_HANDLER(check_brand)
            {
                int ret = JS_CheckBrand(ctx, sp[-2], sp[-1]);
                if (ret < 0)
                    OP_EXCEPTION();
                if (!ret) {
                    JS_ThrowTypeError(ctx, "invalid brand on object");
                    OP_EXCEPTION();
                }
            }
        OP_END
        OP_HANDLER(add_brand)
            if (JS_AddBrand(ctx, sp[-2], sp[-1]) < 0)
                OP_EXCEPTION();
            JS_FreeValue(ctx, sp[-2]);
            JS_FreeValue(ctx, sp[-1]);
            sp -= 2;
        OP_END

        OP_HANDLER(throw)
            JS_Throw(ctx, *--sp);
            OP_EXCEPTION();
        OP_END_NORET

        OP_HANDLER(throw_error)
#define JS_THROW_VAR_RO             0
#define JS_THROW_VAR_REDECL         1
#define JS_THROW_VAR_UNINITIALIZED  2
#define JS_THROW_ERROR_DELETE_SUPER   3
#define JS_THROW_ERROR_ITERATOR_THROW 4
            {
                JSAtom atom;
                int type;
                atom = get_u32(pc);
                type = pc[4];
                pc += 5;
                if (type == JS_THROW_VAR_RO)
                    JS_ThrowTypeErrorReadOnly(ctx, JS_PROP_THROW, atom);
                else
                if (type == JS_THROW_VAR_REDECL)
                    JS_ThrowSyntaxErrorVarRedeclaration(ctx, atom);
                else
                if (type == JS_THROW_VAR_UNINITIALIZED)
                    JS_ThrowReferenceErrorUninitialized(ctx, atom);
                else
                if (type == JS_THROW_ERROR_DELETE_SUPER)
                    JS_ThrowReferenceError(ctx, "unsupported reference to 'super'");
                else
                if (type == JS_THROW_ERROR_ITERATOR_THROW)
                    JS_ThrowTypeError(ctx, "iterator does not have a throw method");
                else
                    JS_ThrowInternalError(ctx, "invalid throw var type %d", type);
            }
            OP_EXCEPTION();
        OP_END_NORET

        OP_HANDLER(eval)
            {
                JSValue obj, ret_val;
                JSValue *call_argv;
                int scope_idx, call_argc, i;
                call_argc = get_u16(pc);
                scope_idx = eval_scope_operand_decode(get_u16(pc + 2));
                pc += 4;
                call_argv = sp - call_argc;
                sf->cur_pc = pc;
                if (js_same_value(ctx, call_argv[-1], ctx->eval_obj)) {
                    if (call_argc >= 1)
                        obj = call_argv[0];
                    else
                        obj = JS_UNDEFINED;
                    ret_val = JS_EvalObject(ctx, JS_UNDEFINED, obj,
                                            JS_EVAL_TYPE_DIRECT, scope_idx);
                } else {
                    ret_val = JS_CallInternal(ctx, call_argv[-1], JS_UNDEFINED,
                                              JS_UNDEFINED, call_argc,
                                              vc(call_argv), 0);
                }
                if (unlikely(JS_IsException(ret_val)))
                    OP_EXCEPTION();
                for(i = -1; i < call_argc; i++)
                    JS_FreeValue(ctx, call_argv[i]);
                sp -= call_argc + 1;
                *sp++ = ret_val;
            }
        OP_END
            /* could merge with OP_apply */
        OP_HANDLER(apply_eval)
            {
                int scope_idx;
                uint32_t len;
                JSValue *tab;
                JSValue obj, ret_val;

                scope_idx = eval_scope_operand_decode(get_u16(pc));
                pc += 2;
                sf->cur_pc = pc;
                tab = build_arg_list(ctx, &len, sp[-1]);
                if (!tab)
                    OP_EXCEPTION();
                if (js_same_value(ctx, sp[-2], ctx->eval_obj)) {
                    if (len >= 1)
                        obj = tab[0];
                    else
                        obj = JS_UNDEFINED;
                    ret_val = JS_EvalObject(ctx, JS_UNDEFINED, obj,
                                            JS_EVAL_TYPE_DIRECT, scope_idx);
                } else {
                    ret_val = JS_Call(ctx, sp[-2], JS_UNDEFINED, len, vc(tab));
                }
                free_arg_list(ctx, tab, len);
                if (unlikely(JS_IsException(ret_val)))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-2]);
                JS_FreeValue(ctx, sp[-1]);
                sp -= 2;
                *sp++ = ret_val;
            }
        OP_END

        OP_HANDLER(regexp)
            {
                sp[-2] = js_regexp_constructor_internal(ctx, JS_UNDEFINED,
                                                        sp[-2], sp[-1]);
                sp--;
                if (JS_IsException(sp[-1]))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(get_super)
            {
                JSValue proto;
                proto = JS_GetPrototype(ctx, sp[-1]);
                if (JS_IsException(proto))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = proto;
            }
        OP_END

        OP_HANDLER(import)
            {
                JSValue val;
                sf->cur_pc = pc;
                val = js_dynamic_import(ctx, sp[-2], sp[-1]);
                if (JS_IsException(val))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-2]);
                JS_FreeValue(ctx, sp[-1]);
                sp--;
                sp[-1] = val;
            }
        OP_END

#define OP_GET_VAR_DEF(name, flag) \
        OP_HANDLER(name) \
            { \
                JSValue val; \
                JSAtom atom = get_u32(pc); \
                pc += 4; \
                sf->cur_pc = pc; \
                val = JS_GetGlobalVar(ctx, atom, flag); \
                if (unlikely(JS_IsException(val))) \
                    OP_EXCEPTION(); \
                *sp++ = val; \
            } \
        OP_END
        OP_GET_VAR_DEF(get_var_undef, 0)
        OP_GET_VAR_DEF(get_var, 1)
#undef OP_GET_VAR_DEF

#define OP_PUT_VAR_DEF(name, flag) \
        OP_HANDLER(name) \
            { \
                int ret; \
                JSAtom atom = get_u32(pc); \
                pc += 4; \
                sf->cur_pc = pc; \
                ret = JS_SetGlobalVar(ctx, atom, sp[-1], flag); \
                sp--; \
                if (unlikely(ret < 0)) \
                    OP_EXCEPTION(); \
            } \
        OP_END
        OP_PUT_VAR_DEF(put_var, 0)
        OP_PUT_VAR_DEF(put_var_init, 1)
#undef OP_PUT_VAR_DEF

        OP_HANDLER(check_define_var)
            {
                JSAtom atom;
                int flags;
                atom = get_u32(pc);
                flags = pc[4];
                pc += 5;
                if (JS_CheckDefineGlobalVar(ctx, atom, flags))
                    OP_EXCEPTION();
            }
        OP_END
        OP_HANDLER(define_var)
            {
                JSAtom atom;
                int flags;
                atom = get_u32(pc);
                flags = pc[4];
                pc += 5;
                if (JS_DefineGlobalVar(ctx, atom, flags))
                    OP_EXCEPTION();
            }
        OP_END
        OP_HANDLER(define_func)
            {
                JSAtom atom;
                int flags;
                atom = get_u32(pc);
                flags = pc[4];
                pc += 5;
                if (JS_DefineGlobalFunction(ctx, atom, sp[-1], flags))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                sp--;
            }
        OP_END

        OP_HANDLER(get_loc)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                sp[0] = js_dup(var_buf[idx]);
                sp++;
            }
        OP_END
        OP_HANDLER(put_loc)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, &var_buf[idx], sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(set_loc)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, &var_buf[idx], js_dup(sp[-1]));
            }
        OP_END
        OP_HANDLER(get_arg)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                sp[0] = js_dup(arg_buf[idx]);
                sp++;
            }
        OP_END
        OP_HANDLER(put_arg)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, &arg_buf[idx], sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(set_arg)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, &arg_buf[idx], js_dup(sp[-1]));
            }
        OP_END

        OP_HANDLER(get_loc8) *sp++ = js_dup(var_buf[*pc++]); OP_END
        OP_HANDLER(put_loc8) set_value(ctx, &var_buf[*pc++], *--sp); OP_END
        OP_HANDLER(set_loc8) set_value(ctx, &var_buf[*pc++], js_dup(sp[-1])); OP_END

        // Observation: get_loc0 and get_loc1 are individually very
        // frequent opcodes _and_ they are very often paired together,
        // making them ideal candidates for opcode fusion.
        OP_HANDLER(get_loc0_loc1)
            *sp++ = js_dup(var_buf[0]);
            *sp++ = js_dup(var_buf[1]);
        OP_END

        OP_HANDLER(get_loc0) *sp++ = js_dup(var_buf[0]); OP_END
        OP_HANDLER(get_loc1) *sp++ = js_dup(var_buf[1]); OP_END
        OP_HANDLER(get_loc2) *sp++ = js_dup(var_buf[2]); OP_END
        OP_HANDLER(get_loc3) *sp++ = js_dup(var_buf[3]); OP_END
        OP_HANDLER(put_loc0) set_value(ctx, &var_buf[0], *--sp); OP_END
        OP_HANDLER(put_loc1) set_value(ctx, &var_buf[1], *--sp); OP_END
        OP_HANDLER(put_loc2) set_value(ctx, &var_buf[2], *--sp); OP_END
        OP_HANDLER(put_loc3) set_value(ctx, &var_buf[3], *--sp); OP_END
        OP_HANDLER(set_loc0) set_value(ctx, &var_buf[0], js_dup(sp[-1])); OP_END
        OP_HANDLER(set_loc1) set_value(ctx, &var_buf[1], js_dup(sp[-1])); OP_END
        OP_HANDLER(set_loc2) set_value(ctx, &var_buf[2], js_dup(sp[-1])); OP_END
        OP_HANDLER(set_loc3) set_value(ctx, &var_buf[3], js_dup(sp[-1])); OP_END
        OP_HANDLER(get_arg0) *sp++ = js_dup(arg_buf[0]); OP_END
        OP_HANDLER(get_arg1) *sp++ = js_dup(arg_buf[1]); OP_END
        OP_HANDLER(get_arg2) *sp++ = js_dup(arg_buf[2]); OP_END
        OP_HANDLER(get_arg3) *sp++ = js_dup(arg_buf[3]); OP_END
        OP_HANDLER(put_arg0) set_value(ctx, &arg_buf[0], *--sp); OP_END
        OP_HANDLER(put_arg1) set_value(ctx, &arg_buf[1], *--sp); OP_END
        OP_HANDLER(put_arg2) set_value(ctx, &arg_buf[2], *--sp); OP_END
        OP_HANDLER(put_arg3) set_value(ctx, &arg_buf[3], *--sp); OP_END
        OP_HANDLER(set_arg0) set_value(ctx, &arg_buf[0], js_dup(sp[-1])); OP_END
        OP_HANDLER(set_arg1) set_value(ctx, &arg_buf[1], js_dup(sp[-1])); OP_END
        OP_HANDLER(set_arg2) set_value(ctx, &arg_buf[2], js_dup(sp[-1])); OP_END
        OP_HANDLER(set_arg3) set_value(ctx, &arg_buf[3], js_dup(sp[-1])); OP_END
        OP_HANDLER(get_var_ref0) *sp++ = js_dup(*OP_VAR_REFS[0]->pvalue); OP_END
        OP_HANDLER(get_var_ref1) *sp++ = js_dup(*OP_VAR_REFS[1]->pvalue); OP_END
        OP_HANDLER(get_var_ref2) *sp++ = js_dup(*OP_VAR_REFS[2]->pvalue); OP_END
        OP_HANDLER(get_var_ref3) *sp++ = js_dup(*OP_VAR_REFS[3]->pvalue); OP_END
        OP_HANDLER(put_var_ref0) set_value(ctx, OP_VAR_REFS[0]->pvalue, *--sp); OP_END
        OP_HANDLER(put_var_ref1) set_value(ctx, OP_VAR_REFS[1]->pvalue, *--sp); OP_END
        OP_HANDLER(put_var_ref2) set_value(ctx, OP_VAR_REFS[2]->pvalue, *--sp); OP_END
        OP_HANDLER(put_var_ref3) set_value(ctx, OP_VAR_REFS[3]->pvalue, *--sp); OP_END
        OP_HANDLER(set_var_ref0) set_value(ctx, OP_VAR_REFS[0]->pvalue, js_dup(sp[-1])); OP_END
        OP_HANDLER(set_var_ref1) set_value(ctx, OP_VAR_REFS[1]->pvalue, js_dup(sp[-1])); OP_END
        OP_HANDLER(set_var_ref2) set_value(ctx, OP_VAR_REFS[2]->pvalue, js_dup(sp[-1])); OP_END
        OP_HANDLER(set_var_ref3) set_value(ctx, OP_VAR_REFS[3]->pvalue, js_dup(sp[-1])); OP_END

        OP_HANDLER(get_var_ref)
            {
                int idx;
                JSValue val;
                idx = get_u16(pc);
                pc += 2;
                val = *OP_VAR_REFS[idx]->pvalue;
                sp[0] = js_dup(val);
                sp++;
            }
        OP_END
        OP_HANDLER(put_var_ref)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, OP_VAR_REFS[idx]->pvalue, sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(set_var_ref)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, OP_VAR_REFS[idx]->pvalue, js_dup(sp[-1]));
            }
        OP_END
        OP_HANDLER(get_var_ref_check)
            {
                int idx;
                JSValue val;
                idx = get_u16(pc);
                pc += 2;
                val = *OP_VAR_REFS[idx]->pvalue;
                if (unlikely(JS_IsUninitialized(val))) {
                    JS_ThrowReferenceErrorUninitialized2(ctx, b, idx, true);
                    OP_EXCEPTION();
                }
                sp[0] = js_dup(val);
                sp++;
            }
        OP_END
        OP_HANDLER(put_var_ref_check)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                if (unlikely(JS_IsUninitialized(*OP_VAR_REFS[idx]->pvalue))) {
                    JS_ThrowReferenceErrorUninitialized2(ctx, b, idx, true);
                    OP_EXCEPTION();
                }
                set_value(ctx, OP_VAR_REFS[idx]->pvalue, sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(put_var_ref_check_init)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                if (unlikely(!JS_IsUninitialized(*OP_VAR_REFS[idx]->pvalue))) {
                    JS_ThrowReferenceErrorUninitialized2(ctx, b, idx, true);
                    OP_EXCEPTION();
                }
                set_value(ctx, OP_VAR_REFS[idx]->pvalue, sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(set_loc_uninitialized)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                set_value(ctx, &var_buf[idx], JS_UNINITIALIZED);
            }
        OP_END
        OP_HANDLER(get_loc_check)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                if (unlikely(JS_IsUninitialized(var_buf[idx]))) {
                    JS_ThrowReferenceErrorUninitialized2(OP_CALLER_CTX, b, idx,
                                                         false);
                    OP_EXCEPTION();
                }
                sp[0] = js_dup(var_buf[idx]);
                sp++;
            }
        OP_END
        OP_HANDLER(put_loc_check)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                if (unlikely(JS_IsUninitialized(var_buf[idx]))) {
                    JS_ThrowReferenceErrorUninitialized2(OP_CALLER_CTX, b, idx,
                                                         false);
                    OP_EXCEPTION();
                }
                set_value(ctx, &var_buf[idx], sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(put_loc_check_init)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                if (unlikely(!JS_IsUninitialized(var_buf[idx]))) {
                    JS_ThrowReferenceError(OP_CALLER_CTX,
                                           "'this' can be initialized only once");
                    OP_EXCEPTION();
                }
                set_value(ctx, &var_buf[idx], sp[-1]);
                sp--;
            }
        OP_END
        OP_HANDLER(close_loc)
            {
                int idx;
                idx = get_u16(pc);
                pc += 2;
                close_lexical_var(ctx, b, sf, idx);
            }
        OP_END

#define OP_MAKE_REF_DEF(name, ref_kind) \
        OP_HANDLER(name) \
            { \
                JSVarRef *var_ref; \
                JSProperty *pr; \
                JSAtom atom = get_u32(pc); \
                int idx = get_u16(pc + 4); \
                pc += 6; \
                *sp++ = JS_NewObjectProto(ctx, JS_NULL); \
                if (unlikely(JS_IsException(sp[-1]))) \
                    OP_EXCEPTION(); \
                if ((ref_kind) == 2) { \
                    var_ref = OP_VAR_REFS[idx]; \
                    JS_REF_COUNT_INC(var_ref); \
                } else { \
                    var_ref = get_var_ref(ctx, sf, idx, (ref_kind) == 1); \
                    if (!var_ref) \
                        OP_EXCEPTION(); \
                } \
                pr = add_property(ctx, JS_VALUE_GET_OBJ(sp[-1]), atom, \
                                  JS_PROP_WRITABLE | JS_PROP_VARREF); \
                if (!pr) { \
                    free_var_ref(ctx->rt, var_ref); \
                    OP_EXCEPTION(); \
                } \
                pr->u.var_ref = var_ref; \
                *sp++ = JS_AtomToValue(ctx, atom); \
            } \
        OP_END
        OP_MAKE_REF_DEF(make_loc_ref, 0)
        OP_MAKE_REF_DEF(make_arg_ref, 1)
        OP_MAKE_REF_DEF(make_var_ref_ref, 2)
#undef OP_MAKE_REF_DEF
        OP_HANDLER(make_var_ref)
            {
                JSAtom atom;
                atom = get_u32(pc);
                pc += 4;

                if (JS_GetGlobalVarRef(ctx, atom, sp))
                    OP_EXCEPTION();
                sp += 2;
            }
        OP_END

        OP_HANDLER(goto)
            pc += (int32_t)get_u32(pc);
            if (unlikely(js_poll_interrupts(ctx)))
                OP_EXCEPTION();
        OP_END
        OP_HANDLER(goto16)
            pc += (int16_t)get_u16(pc);
            if (unlikely(js_poll_interrupts(ctx)))
                OP_EXCEPTION();
        OP_END
        OP_HANDLER(goto8)
            pc += (int8_t)pc[0];
            if (likely(--ctx->interrupt_counter > 0))
                OP_EARLY_END;
#if TAIL_CALL_DISPATCH
            __attribute__((musttail)) return js_vm_op_poll_interrupt_slow(JS_OP_ARGS);
#else
            if (unlikely(__js_poll_interrupts(ctx)))
                OP_EXCEPTION();
#endif
        OP_END
        OP_HANDLER(if_true)
            {
                JSValue op1 = sp[-1];
                if (likely((uint32_t)JS_VALUE_GET_TAG(op1) <= JS_TAG_UNDEFINED)) {
                    sp--;
                    pc += JS_VALUE_GET_INT(op1) ? (int32_t)get_u32(pc) : 4;
                    if (likely(--ctx->interrupt_counter > 0))
                        OP_EARLY_END;
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_poll_interrupt_slow(JS_OP_ARGS);
#else
                    if (unlikely(__js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                } else {
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_if_true_slow(JS_OP_ARGS);
#else
                    sp--;
                    int res = JS_ToBoolFree(ctx, op1);
                    pc += res ? (int32_t)get_u32(pc) : 4;
                    if (unlikely(js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                }
            }
        OP_END
        OP_HANDLER(if_false)
            {
                JSValue op1 = sp[-1];
                if (likely((uint32_t)JS_VALUE_GET_TAG(op1) <= JS_TAG_UNDEFINED)) {
                    sp--;
                    pc += JS_VALUE_GET_INT(op1) ? 4 : (int32_t)get_u32(pc);
                    if (likely(--ctx->interrupt_counter > 0))
                        OP_EARLY_END;
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_poll_interrupt_slow(JS_OP_ARGS);
#else
                    if (unlikely(__js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                } else {
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_if_false_slow(JS_OP_ARGS);
#else
                    sp--;
                    int res = JS_ToBoolFree(ctx, op1);
                    pc += res ? 4 : (int32_t)get_u32(pc);
                    if (unlikely(js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                }
            }
        OP_END
        OP_HANDLER(if_true8)
            {
                JSValue op1 = sp[-1];
                if (likely((uint32_t)JS_VALUE_GET_TAG(op1) <= JS_TAG_UNDEFINED)) {
                    sp--;
                    pc += JS_VALUE_GET_INT(op1) ? (int8_t)pc[0] : 1;
                    if (likely(--ctx->interrupt_counter > 0))
                        OP_EARLY_END;
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_poll_interrupt_slow(JS_OP_ARGS);
#else
                    if (unlikely(__js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                } else {
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_if_true8_slow(JS_OP_ARGS);
#else
                    sp--;
                    int res = JS_ToBoolFree(ctx, op1);
                    pc += res ? (int8_t)pc[0] : 1;
                    if (unlikely(js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                }
            }
        OP_END
        OP_HANDLER(if_false8)
            {
                JSValue op1 = sp[-1];
                if (likely((uint32_t)JS_VALUE_GET_TAG(op1) <= JS_TAG_UNDEFINED)) {
                    sp--;
                    pc += JS_VALUE_GET_INT(op1) ? 1 : (int8_t)pc[0];
                    if (likely(--ctx->interrupt_counter > 0))
                        OP_EARLY_END;
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_poll_interrupt_slow(JS_OP_ARGS);
#else
                    if (unlikely(__js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                } else {
#if TAIL_CALL_DISPATCH
                    __attribute__((musttail)) return js_vm_op_if_false8_slow(JS_OP_ARGS);
#else
                    sp--;
                    int res = JS_ToBoolFree(ctx, op1);
                    pc += res ? 1 : (int8_t)pc[0];
                    if (unlikely(js_poll_interrupts(ctx)))
                        OP_EXCEPTION();
#endif
                }
            }
        OP_END
        OP_HANDLER(catch)
            {
                int32_t diff;
                diff = get_u32(pc);
                sp[0] = JS_NewCatchOffset(ctx, pc + diff - b->byte_code_buf);
                sp++;
                pc += 4;
            }
        OP_END
        OP_HANDLER(gosub)
            {
                int32_t diff;
                diff = get_u32(pc);
                /* XXX: should have a different tag to avoid security flaw */
                sp[0] = js_int32(pc + 4 - b->byte_code_buf);
                sp++;
                pc += diff;
            }
        OP_END
        OP_HANDLER(ret)
            {
                JSValue op1;
                uint32_t pos;
                op1 = sp[-1];
                if (unlikely(JS_VALUE_GET_TAG(op1) != JS_TAG_INT))
                    goto ret_fail;
                pos = JS_VALUE_GET_INT(op1);
                if (unlikely(pos >= b->byte_code_len)) {
                ret_fail:
                    JS_ThrowInternalError(ctx, "invalid ret value");
                    OP_EXCEPTION();
                }
                sp--;
                pc = b->byte_code_buf + pos;
            }
        OP_END

        OP_HANDLER(for_in_start)
            sf->cur_pc = pc;
            if (js_for_in_start(ctx, sp))
                OP_EXCEPTION();
        OP_END
        OP_HANDLER(for_in_next)
            sf->cur_pc = pc;
            if (js_for_in_next(ctx, sp))
                OP_EXCEPTION();
            sp += 2;
        OP_END
        OP_HANDLER(for_of_start)
            sf->cur_pc = pc;
            if (js_for_of_start(ctx, sp, false))
                OP_EXCEPTION();
            sp += 1;
            *sp++ = JS_NewCatchOffset(ctx, 0);
        OP_END
        OP_HANDLER(for_of_next)
            {
                int offset = -3 - pc[0];
                pc += 1;
                sf->cur_pc = pc;
                if (js_for_of_next(ctx, sp, offset))
                    OP_EXCEPTION();
                sp += 2;
            }
        OP_END
        OP_HANDLER(for_await_of_start)
            sf->cur_pc = pc;
            if (js_for_of_start(ctx, sp, true))
                OP_EXCEPTION();
            sp += 1;
            *sp++ = JS_NewCatchOffset(ctx, 0);
        OP_END
        OP_HANDLER(iterator_get_value_done)
            sf->cur_pc = pc;
            if (js_iterator_get_value_done(ctx, sp))
                OP_EXCEPTION();
            sp += 1;
        OP_END
        OP_HANDLER(check_object)
            if (unlikely(!JS_IsObject(sp[-1]))) {
                JS_ThrowTypeErrorNotAnObject(ctx);
                OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(iterator_close)
            /* iter_obj next catch_offset -> */
            sp--; /* drop the catch offset to avoid getting caught by exception */
            JS_FreeValue(ctx, sp[-1]); /* drop the next method */
            sp--;
            if (!JS_IsUndefined(sp[-1])) {
                sf->cur_pc = pc;
                if (JS_IteratorClose(ctx, sp[-1], false))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
            }
            sp--;
        OP_END
        OP_HANDLER(nip_catch)
            {
                JSValue ret_val;
                /* catch_offset ... ret_val -> ret_eval */
                ret_val = *--sp;
                while (sp > OP_STACK_BUF &&
                       JS_VALUE_GET_TAG(sp[-1]) != JS_TAG_CATCH_OFFSET) {
                    JS_FreeValue(ctx, *--sp);
                }
                if (unlikely(sp == OP_STACK_BUF)) {
                    JS_ThrowInternalError(ctx, "nip_catch");
                    JS_FreeValue(ctx, ret_val);
                    OP_EXCEPTION();
                }
                sp[-1] = ret_val;
            }
        OP_END

        OP_HANDLER(using_dispose_init)
            sp[0] = JS_UNINITIALIZED;
            sp++;
        OP_END

        OP_HANDLER(using_dispose)
            {
                int idx;
                JSValueConst val, method;
                JSValue ret, error_state;

                idx = get_u16(pc);
                pc += 2;
                val = var_buf[idx];
                method = var_buf[idx + 1];
                error_state = sp[-1];

                if (JS_IsNull(val) || JS_IsUndefined(val) ||
                    JS_IsUninitialized(val)) {
                    // null/undefined (spec-permitted) or uninitialized
                    // (declaration threw before assignment).
                    OP_EARLY_END;
                }
                sf->cur_pc = pc;
                ret = JS_Call(ctx, method, val, 0, NULL);
                if (JS_IsException(ret)) {
                    JSValue new_error = JS_GetException(ctx);
                    if (!JS_IsUninitialized(error_state)) {
                        JSValue se;
                        se = js_new_suppressed_error(ctx, new_error,
                                                     error_state);
                        JS_FreeValue(ctx, new_error);
                        JS_FreeValue(ctx, error_state);
                        if (JS_IsException(se)) {
                            sp[-1] = JS_GetException(ctx);
                        } else {
                            sp[-1] = se;
                        }
                    } else {
                        sp[-1] = new_error;
                    }
                } else {
                    JS_FreeValue(ctx, ret);
                }
            }
        OP_END

        OP_HANDLER(using_dispose_async)
            {
                int idx;
                JSValueConst val, method;
                JSValue ret;

                idx = get_u16(pc);
                pc += 2;
                val = var_buf[idx];
                method = var_buf[idx + 1];

                if (JS_IsNull(val) || JS_IsUndefined(val) ||
                    JS_IsUninitialized(val)) {
                    sp[0] = JS_UNDEFINED;
                    sp++;
                    OP_EARLY_END;
                }
                sf->cur_pc = pc;
                ret = JS_Call(ctx, method, val, 0, NULL);
                if (JS_IsException(ret))
                    OP_EXCEPTION();
                sp[0] = ret;
                sp++;
            }
        OP_END

        OP_HANDLER(using_dispose_merge)
            {
                JSValue new_error = sp[-1];
                JSValue error_state = sp[-2];
                sp--;
                if (!JS_IsUninitialized(error_state)) {
                    JSValue se = js_new_suppressed_error(ctx, new_error,
                                                         error_state);
                    JS_FreeValue(ctx, new_error);
                    JS_FreeValue(ctx, error_state);
                    if (JS_IsException(se)) {
                        sp[-1] = JS_GetException(ctx);
                    } else {
                        sp[-1] = se;
                    }
                } else {
                    sp[-1] = new_error;
                }
            }
        OP_END

        OP_HANDLER(using_dispose_end)
            {
                JSValue error_state = sp[-1];
                sp--;
                if (!JS_IsUninitialized(error_state)) {
                    JS_Throw(ctx, error_state);
                    OP_EXCEPTION();
                }
            }
        OP_END

        OP_HANDLER(using_check)
            {
                int hint = pc[0];
                JSValue method;
                pc += 1;
                sf->cur_pc = pc;
                if (js_op_using_check(ctx, sp[-1], hint, &method))
                    OP_EXCEPTION();
                sp[0] = method;
                sp++;
            }
        OP_END

        OP_HANDLER(iterator_next)
            /* stack: iter_obj next catch_offset val */
            {
                JSValue ret;
                sf->cur_pc = pc;
                ret = JS_Call(ctx, sp[-3], sp[-4], 1, vc(sp - 1));
                if (JS_IsException(ret))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = ret;
            }
        OP_END

        OP_HANDLER(iterator_call)
            /* stack: iter_obj next catch_offset val */
            {
                JSValue method, ret;
                bool ret_flag;
                int flags;
                flags = *pc++;
                sf->cur_pc = pc;
                method = JS_GetProperty(ctx, sp[-4], (flags & 1) ?
                                        JS_ATOM_throw : JS_ATOM_return);
                if (JS_IsException(method))
                    OP_EXCEPTION();
                if (JS_IsUndefined(method) || JS_IsNull(method)) {
                    ret_flag = true;
                } else {
                    if (flags & 2) {
                        /* no argument */
                        ret = JS_CallFree(ctx, method, sp[-4],
                                          0, NULL);
                    } else {
                        ret = JS_CallFree(ctx, method, sp[-4],
                                          1, vc(sp - 1));
                    }
                    if (JS_IsException(ret))
                        OP_EXCEPTION();
                    JS_FreeValue(ctx, sp[-1]);
                    sp[-1] = ret;
                    ret_flag = false;
                }
                sp[0] = js_bool(ret_flag);
                sp += 1;
            }
        OP_END

        OP_HANDLER(lnot)
            {
                int res;
                JSValue op1;

                op1 = sp[-1];
                if ((uint32_t)JS_VALUE_GET_TAG(op1) <= JS_TAG_UNDEFINED) {
                    res = JS_VALUE_GET_INT(op1) != 0;
                } else {
                    res = JS_ToBoolFree(ctx, op1);
                }
                sp[-1] = js_bool(!res);
            }
        OP_END

        OP_HANDLER(get_field)
            {
                JSValue val, obj;
                JSAtom atom;
                JSObject *p;
                JSProperty *pr;
                JSShapeProperty *prs;

                atom = get_u32(pc);
                pc += 4;

                obj = sp[-1];
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    p = JS_VALUE_GET_OBJ(obj);
                    for(;;) {
                        prs = find_own_property(&pr, p, atom);
                        if (prs) {
                            /* found */
                            if (unlikely(prs->flags & JS_PROP_TMASK))
                                goto get_field_slow_path;
                            val = js_dup(pr->u.value);
                            break;
                        }
                        if (unlikely(p->is_exotic)) {
                            // XXX: should avoid the slow path for arrays
                            // and typed arrays by ensuring that 'prop' is
                            // not numeric
                            obj = JS_MKPTR(JS_TAG_OBJECT, p);
                            goto get_field_slow_path;
                        }
                        p = p->shape->proto;
                        if (!p) {
                            val = JS_UNDEFINED;
                            break;
                        }
                    }
                } else {
                get_field_slow_path:
                    sf->cur_pc = pc;
                    val = JS_GetPropertyInternal(ctx, obj, atom, sp[-1], false);
                    if (unlikely(JS_IsException(val)))
                        OP_EXCEPTION();
                }
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = val;
            }
        OP_END

        OP_HANDLER(get_field2)
            {
                JSValue val, obj;
                JSAtom atom;
                JSObject *p;
                JSProperty *pr;
                JSShapeProperty *prs;

                atom = get_u32(pc);
                pc += 4;

                obj = sp[-1];
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    p = JS_VALUE_GET_OBJ(obj);
                    for(;;) {
                        prs = find_own_property(&pr, p, atom);
                        if (prs) {
                            /* found */
                            if (unlikely(prs->flags & JS_PROP_TMASK))
                                goto get_field2_slow_path;
                            val = js_dup(pr->u.value);
                            break;
                        }
                        if (unlikely(p->is_exotic)) {
                            // XXX: should avoid the slow path for arrays
                            // and typed arrays by ensuring that 'prop' is
                            // not numeric
                            obj = JS_MKPTR(JS_TAG_OBJECT, p);
                            goto get_field2_slow_path;
                        }
                        p = p->shape->proto;
                        if (!p) {
                            val = JS_UNDEFINED;
                            break;
                        }
                    }
                } else {
                get_field2_slow_path:
                    sf->cur_pc = pc;
                    val = JS_GetPropertyInternal(ctx, obj, atom, sp[-1], false);
                    if (unlikely(JS_IsException(val)))
                        OP_EXCEPTION();
                }
                *sp++ = val;
            }
        OP_END

        OP_HANDLER(put_field)
            {
                int ret;
                JSValue obj;
                JSAtom atom;
                JSObject *p;
                JSProperty *pr;
                JSShapeProperty *prs;

                atom = get_u32(pc);
                pc += 4;

                obj = sp[-2];
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    p = JS_VALUE_GET_OBJ(obj);
                    prs = find_own_property(&pr, p, atom);
                    if (!prs)
                        goto put_field_slow_path;
                    if (likely((prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE |
                                              JS_PROP_LENGTH)) == JS_PROP_WRITABLE)) {
                        /* fast path */
                        set_value(ctx, &pr->u.value, sp[-1]);
                    } else {
                        goto put_field_slow_path;
                    }
                    JS_FreeValue(ctx, obj);
                    sp -= 2;
                } else {
                put_field_slow_path:
                    sf->cur_pc = pc;
                    ret = JS_SetPropertyInternal2(ctx, obj, atom, sp[-1], obj,
                                                  JS_PROP_THROW_STRICT);
                    JS_FreeValue(ctx, obj);
                    sp -= 2;
                    if (unlikely(ret < 0))
                        OP_EXCEPTION();
                }
            }
        OP_END

        OP_HANDLER(private_symbol)
            {
                JSAtom atom;
                JSValue val;

                atom = get_u32(pc);
                pc += 4;
                val = JS_NewSymbolFromAtom(ctx, atom, JS_ATOM_TYPE_PRIVATE);
                if (JS_IsException(val))
                    OP_EXCEPTION();
                *sp++ = val;
            }
        OP_END

        OP_HANDLER(get_private_field)
            {
                JSValue val;
                sf->cur_pc = pc;
                val = JS_GetPrivateField(ctx, sp[-2], sp[-1]);
                JS_FreeValue(ctx, sp[-1]);
                JS_FreeValue(ctx, sp[-2]);
                sp[-2] = val;
                sp--;
                if (unlikely(JS_IsException(val)))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(put_private_field)
            {
                int ret;
                sf->cur_pc = pc;
                ret = JS_SetPrivateField(ctx, sp[-3], sp[-1], sp[-2]);
                JS_FreeValue(ctx, sp[-3]);
                JS_FreeValue(ctx, sp[-1]);
                sp -= 3;
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(define_private_field)
            {
                int ret;
                ret = JS_DefinePrivateField(ctx, sp[-3], sp[-2], sp[-1]);
                JS_FreeValue(ctx, sp[-2]);
                sp -= 2;
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(define_field)
            {
                int ret;
                JSAtom atom;
                atom = get_u32(pc);
                pc += 4;

                ret = JS_DefinePropertyValue(ctx, sp[-2], atom, sp[-1],
                                             JS_PROP_C_W_E | JS_PROP_THROW);
                sp--;
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(set_name)
            {
                int ret;
                JSAtom atom;
                atom = get_u32(pc);
                pc += 4;

                ret = JS_DefineObjectName(ctx, sp[-1], atom, JS_PROP_CONFIGURABLE);
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END
        OP_HANDLER(set_name_computed)
            {
                int ret;
                ret = JS_DefineObjectNameComputed(ctx, sp[-1], sp[-2], JS_PROP_CONFIGURABLE);
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END
        OP_HANDLER(set_proto)
            {
                JSValue proto;
                proto = sp[-1];
                if (JS_IsObject(proto) || JS_IsNull(proto)) {
                    if (JS_SetPrototypeInternal(ctx, sp[-2], proto, true) < 0)
                        OP_EXCEPTION();
                }
                JS_FreeValue(ctx, proto);
                sp--;
            }
        OP_END
        OP_HANDLER(set_home_object)
            js_method_set_home_object(ctx, sp[-1], sp[-2]);
        OP_END
#define OP_DEFINE_METHOD_METHOD 0
#define OP_DEFINE_METHOD_GETTER 1
#define OP_DEFINE_METHOD_SETTER 2
#define OP_DEFINE_METHOD_ENUMERABLE 4
#define OP_DEFINE_METHOD_DEF(name, is_computed_val) \
        OP_HANDLER(name) \
            { \
                JSValue getter, setter, value, obj; \
                JSAtom atom; \
                int flags, ret, op_flags; \
                bool is_computed = (is_computed_val); \
                if (is_computed) { \
                    atom = JS_ValueToAtom(ctx, sp[-2]); \
                    if (unlikely(atom == JS_ATOM_NULL)) \
                        OP_EXCEPTION(); \
                } else { \
                    atom = get_u32(pc); \
                    pc += 4; \
                } \
                op_flags = *pc++; \
                obj = sp[-2 - is_computed]; \
                flags = JS_PROP_HAS_CONFIGURABLE | JS_PROP_CONFIGURABLE | \
                    JS_PROP_HAS_ENUMERABLE | JS_PROP_THROW; \
                if (op_flags & OP_DEFINE_METHOD_ENUMERABLE) \
                    flags |= JS_PROP_ENUMERABLE; \
                op_flags &= 3; \
                value = JS_UNDEFINED; \
                getter = JS_UNDEFINED; \
                setter = JS_UNDEFINED; \
                if (op_flags == OP_DEFINE_METHOD_METHOD) { \
                    value = sp[-1]; \
                    flags |= JS_PROP_HAS_VALUE | JS_PROP_HAS_WRITABLE | JS_PROP_WRITABLE; \
                } else if (op_flags == OP_DEFINE_METHOD_GETTER) { \
                    getter = sp[-1]; \
                    flags |= JS_PROP_HAS_GET; \
                } else { \
                    setter = sp[-1]; \
                    flags |= JS_PROP_HAS_SET; \
                } \
                ret = js_method_set_properties(ctx, sp[-1], atom, flags, obj); \
                if (ret >= 0) { \
                    ret = JS_DefineProperty(ctx, obj, atom, value, \
                                            getter, setter, flags); \
                } \
                JS_FreeValue(ctx, sp[-1]); \
                if (is_computed) { \
                    JS_FreeAtom(ctx, atom); \
                    JS_FreeValue(ctx, sp[-2]); \
                } \
                sp -= 1 + is_computed; \
                if (unlikely(ret < 0)) \
                    OP_EXCEPTION(); \
            } \
        OP_END
        OP_DEFINE_METHOD_DEF(define_method, false)
        OP_DEFINE_METHOD_DEF(define_method_computed, true)
#undef OP_DEFINE_METHOD_DEF

#define OP_DEFINE_CLASS_DEF(name, is_computed) \
        OP_HANDLER(name) \
            { \
                JSAtom atom = get_u32(pc); \
                int class_flags = pc[4]; \
                pc += 5; \
                if (js_op_define_class(ctx, sp, atom, class_flags, \
                                       OP_VAR_REFS, sf, (is_computed)) < 0) \
                    OP_EXCEPTION(); \
            } \
        OP_END
        OP_DEFINE_CLASS_DEF(define_class, false)
        OP_DEFINE_CLASS_DEF(define_class_computed, true)
#undef OP_DEFINE_CLASS_DEF

        OP_HANDLER(get_array_el)
            {
                JSValue val;

                /* fast path: regular/typed array element by int index */
                if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_OBJECT &&
                           JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_INT)) {
                    JSObject *p = JS_VALUE_GET_OBJ(sp[-2]);
                    uint32_t idx = JS_VALUE_GET_INT(sp[-1]);
                    if (likely(p->class_id == JS_CLASS_ARRAY &&
                               idx < p->u.array.count && JS_REF_COUNT(p) > 1)) {
                        val = js_dup(p->u.array.u.values[idx]);
                        JS_REF_COUNT_DEC(p);
                        sp[-2] = val;
                        sp--;
                        OP_EARLY_END;
                    }
                }
#if TAIL_CALL_DISPATCH
                __attribute__((musttail)) return js_vm_op_get_array_el_slow(JS_OP_ARGS);
#else
                if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_OBJECT &&
                           JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_INT)) {
                    JSObject *p = JS_VALUE_GET_OBJ(sp[-2]);
                    uint32_t idx = JS_VALUE_GET_INT(sp[-1]);
                    if (js_get_fast_array_element(ctx, p, idx, &val)) {
                        JS_FreeValue(ctx, sp[-2]);
                        sp[-2] = val;
                        sp--;
                        OP_EARLY_END;
                    }
                }
                sf->cur_pc = pc;
                val = JS_GetPropertyValue(ctx, sp[-2], sp[-1]);
                JS_FreeValue(ctx, sp[-2]);
                sp[-2] = val;
                sp--;
                if (unlikely(JS_IsException(val)))
                    OP_EXCEPTION();
#endif
            }
        OP_END

        OP_HANDLER(get_array_el2)
            {
                JSValue val;

                /* fast path: regular/typed array element by int index */
                if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_OBJECT &&
                           JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_INT)) {
                    JSObject *p = JS_VALUE_GET_OBJ(sp[-2]);
                    uint32_t idx = JS_VALUE_GET_INT(sp[-1]);
                    if (likely(p->class_id == JS_CLASS_ARRAY &&
                               idx < p->u.array.count)) {
                        sp[-1] = js_dup(p->u.array.u.values[idx]);
                        OP_EARLY_END;
                    }
                    if (js_get_fast_array_element(ctx, p, idx, &val)) {
                        sp[-1] = val;
                        OP_EARLY_END;
                    }
                }
                sf->cur_pc = pc;
                val = JS_GetPropertyValue(ctx, sp[-2], sp[-1]);
                sp[-1] = val;
                if (unlikely(JS_IsException(val)))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(get_ref_value)
            {
                JSValue val;
                sf->cur_pc = pc;
                if (unlikely(JS_IsUndefined(sp[-2]))) {
                    JSAtom atom = JS_ValueToAtom(ctx, sp[-1]);
                    if (atom != JS_ATOM_NULL) {
                        JS_ThrowReferenceErrorNotDefined(ctx, atom);
                        JS_FreeAtom(ctx, atom);
                    }
                    OP_EXCEPTION();
                }
                val = JS_GetPropertyValue(ctx, sp[-2],
                                          js_dup(sp[-1]));
                if (unlikely(JS_IsException(val)))
                    OP_EXCEPTION();
                sp[0] = val;
                sp++;
            }
        OP_END

        OP_HANDLER(get_super_value)
            {
                JSValue val;
                JSAtom atom;
                sf->cur_pc = pc;
                atom = JS_ValueToAtom(ctx, sp[-1]);
                if (unlikely(atom == JS_ATOM_NULL))
                    OP_EXCEPTION();
                val = JS_GetPropertyInternal(ctx, sp[-2], atom, sp[-3], false);
                JS_FreeAtom(ctx, atom);
                if (unlikely(JS_IsException(val)))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                JS_FreeValue(ctx, sp[-2]);
                JS_FreeValue(ctx, sp[-3]);
                sp[-3] = val;
                sp -= 2;
            }
        OP_END

        OP_HANDLER(put_array_el)
            {
                JSValue val = sp[-1];
                if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_INT &&
                           JS_VALUE_GET_TAG(sp[-3]) == JS_TAG_OBJECT)) {
                    uint32_t idx = JS_VALUE_GET_INT(sp[-2]);
                    JSObject *p = JS_VALUE_GET_OBJ(sp[-3]);
                    if (likely(p->class_id == JS_CLASS_ARRAY &&
                               idx < (uint32_t)p->u.array.count &&
                               JS_REF_COUNT(p) > 1)) {
                        JSValue old_val = p->u.array.u.values[idx];
                        if (likely(!JS_VALUE_HAS_REF_COUNT(old_val))) {
                            p->u.array.u.values[idx] = val;
                            JS_REF_COUNT_DEC(p);
                            sp -= 3;
                            OP_EARLY_END;
                        } else if (likely(JS_REF_COUNT(JS_VALUE_GET_PTR(old_val)) > 1)) {
                            p->u.array.u.values[idx] = val;
                            JS_REF_COUNT_DEC(JS_VALUE_GET_PTR(old_val));
                            JS_REF_COUNT_DEC(p);
                            sp -= 3;
                            OP_EARLY_END;
                        }
                    }
                }
#if TAIL_CALL_DISPATCH
                __attribute__((musttail)) return js_vm_op_put_array_el_slow(JS_OP_ARGS);
#else
                {
                    int ret;
                    if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_INT &&
                               JS_VALUE_GET_TAG(sp[-3]) == JS_TAG_OBJECT)) {
                        uint32_t idx = JS_VALUE_GET_INT(sp[-2]);
                        JSObject *p = JS_VALUE_GET_OBJ(sp[-3]);
                        if (likely(p->class_id == JS_CLASS_ARRAY &&
                                   idx == (uint32_t)p->u.array.count &&
                                   p->fast_array &&
                                   p->extensible &&
                                   p->shape->proto == JS_VALUE_GET_OBJ(ctx->class_proto[JS_CLASS_ARRAY]) &&
                                   ctx->std_array_prototype &&
                                   JS_VALUE_GET_TAG(p->prop[0].u.value) == JS_TAG_INT)) {
                            uint32_t new_len = idx + 1;
                            uint32_t array_len = JS_VALUE_GET_INT(p->prop[0].u.value);
                            if (likely(new_len <= p->u.array.u1.size)) {
                                p->u.array.u.values[idx] = val;
                                p->u.array.count = new_len;
                                if (new_len > array_len)
                                    p->prop[0].u.value = js_int32(new_len);
                                JS_FreeValue(ctx, sp[-3]);
                                sp -= 3;
                                OP_EARLY_END;
                            }
                        }
                    }
                    sf->cur_pc = pc;
                    ret = JS_SetPropertyValue(ctx, sp[-3], sp[-2], sp[-1], JS_PROP_THROW_STRICT);
                    JS_FreeValue(ctx, sp[-3]);
                    sp -= 3;
                    if (unlikely(ret < 0))
                        OP_EXCEPTION();
                }
#endif
            }
        OP_END

        OP_HANDLER(put_ref_value)
            {
                int ret, flags;
                sf->cur_pc = pc;
                flags = JS_PROP_THROW_STRICT;
                if (unlikely(JS_IsUndefined(sp[-3]))) {
                    if (is_strict_mode(ctx)) {
                        JSAtom atom = JS_ValueToAtom(ctx, sp[-2]);
                        if (atom != JS_ATOM_NULL) {
                            JS_ThrowReferenceErrorNotDefined(ctx, atom);
                            JS_FreeAtom(ctx, atom);
                        }
                        OP_EXCEPTION();
                    } else {
                        sp[-3] = js_dup(ctx->global_obj);
                    }
                } else {
                    if (is_strict_mode(ctx))
                        flags |= JS_PROP_NO_ADD;
                }
                ret = JS_SetPropertyValue(ctx, sp[-3], sp[-2], sp[-1], flags);
                JS_FreeValue(ctx, sp[-3]);
                sp -= 3;
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(put_super_value)
            {
                int ret;
                JSAtom atom;
                sf->cur_pc = pc;
                if (JS_VALUE_GET_TAG(sp[-3]) != JS_TAG_OBJECT) {
                    JS_ThrowTypeErrorNotAnObject(ctx);
                    OP_EXCEPTION();
                }
                atom = JS_ValueToAtom(ctx, sp[-2]);
                if (unlikely(atom == JS_ATOM_NULL))
                    OP_EXCEPTION();
                ret = JS_SetPropertyInternal2(ctx,
                                              sp[-3], atom,
                                              sp[-1], sp[-4],
                                              JS_PROP_THROW_STRICT);
                JS_FreeAtom(ctx, atom);
                JS_FreeValue(ctx, sp[-4]);
                JS_FreeValue(ctx, sp[-3]);
                JS_FreeValue(ctx, sp[-2]);
                sp -= 4;
                if (ret < 0)
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(define_array_el)
            {
                int ret;
                ret = JS_DefinePropertyValueValue(ctx, sp[-3], js_dup(sp[-2]), sp[-1],
                                                  JS_PROP_C_W_E | JS_PROP_THROW);
                sp -= 1;
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(append)    /* array pos enumobj -- array pos */
            {
                sf->cur_pc = pc;
                if (js_append_enumerate(ctx, sp))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, *--sp);
            }
        OP_END

        OP_HANDLER(copy_data_properties)    /* target source excludeList */
            {
                // stack offsets (-1 based):
                // 2 bits for target,
                // 3 bits for source,
                // 2 bits for exclusionList
                int mask;

                mask = *pc++;
                sf->cur_pc = pc;
                if (JS_CopyDataProperties(ctx, sp[-1 - (mask & 3)],
                                          sp[-1 - ((mask >> 2) & 7)],
                                          sp[-1 - ((mask >> 5) & 7)], 0))
                    OP_EXCEPTION();
            }
        OP_END

        OP_HANDLER(add)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    int64_t r;
                    r = (int64_t)JS_VALUE_GET_INT(op1) + JS_VALUE_GET_INT(op2);
                    if (unlikely(r < INT32_MIN || r > INT32_MAX))
                        sp[-2] = js_float64(r);
                    else
                        sp[-2] = js_int32(r);
                    sp--;
                } else if (JS_VALUE_IS_BOTH_FLOAT(op1, op2)) {
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    sp[-2] = js_float64(JS_VALUE_GET_FLOAT64(op1) +
                                        JS_VALUE_GET_FLOAT64(op2));
                    JS_X87_FPCW_RESTORE(fpcw);
                    sp--;
                } else if (JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op1)) ||
                           JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op2))) {
                    /* mixed int/float; the BOTH_FLOAT fast path above is unchanged */
                    double d1, d2;
                    if (!js_arith_to_float64(op1, &d1) ||
                        !js_arith_to_float64(op2, &d2))
                        goto add_slow_case;
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    sp[-2] = js_float64(d1 + d2);
                    JS_X87_FPCW_RESTORE(fpcw);
                    sp--;
                } else {
                add_slow_case:
                    sf->cur_pc = pc;
                    if (js_add_slow(ctx, sp))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(add_loc)
            {
                JSValue *pv;
                int idx;
                idx = *pc;
                pc += 1;

                pv = &var_buf[idx];
                if (likely(JS_VALUE_IS_BOTH_INT(*pv, sp[-1]))) {
                    int64_t r;
                    r = (int64_t)JS_VALUE_GET_INT(*pv) +
                        JS_VALUE_GET_INT(sp[-1]);
                    if (unlikely((int)r != r))
                        *pv = __JS_NewFloat64((double)r);
                    else
                        *pv = js_int32(r);
                    sp--;
                    OP_EARLY_END;
                }
#if TAIL_CALL_DISPATCH
                __attribute__((musttail)) return js_vm_op_add_loc_slow(JS_OP_ARGS);
#else
                if (JS_VALUE_GET_TAG(*pv) == JS_TAG_STRING) {
                    JSValue op1;
                    op1 = sp[-1];
                    sp--;
                    sf->cur_pc = pc;
                    op1 = JS_ToPrimitiveFree(ctx, op1, HINT_NONE);
                    if (JS_IsException(op1))
                        OP_EXCEPTION();
                    op1 = JS_ConcatString(ctx, js_dup(*pv), op1);
                    if (JS_IsException(op1))
                        OP_EXCEPTION();
                    set_value(ctx, pv, op1);
                } else {
                    JSValue ops[2];
                    sf->cur_pc = pc;
                    ops[0] = js_dup(*pv);
                    ops[1] = sp[-1];
                    sp--;
                    if (js_add_slow(ctx, ops + 2))
                        OP_EXCEPTION();
                    set_value(ctx, pv, ops[0]);
                }
#endif
            }
        OP_END
        OP_HANDLER(sub)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    int64_t r;
                    r = (int64_t)JS_VALUE_GET_INT(op1) - JS_VALUE_GET_INT(op2);
                    if (unlikely((int)r != r))
                        sp[-2] = __JS_NewFloat64((double)r);
                    else
                        sp[-2] = js_int32(r);
                    sp--;
                } else if (JS_VALUE_IS_BOTH_FLOAT(op1, op2)) {
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    sp[-2] = js_float64(JS_VALUE_GET_FLOAT64(op1) -
                                        JS_VALUE_GET_FLOAT64(op2));
                    JS_X87_FPCW_RESTORE(fpcw);
                    sp--;
                } else if (JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op1)) ||
                           JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op2))) {
                    /* mixed int/float; the BOTH_FLOAT fast path above is unchanged */
                    double d1, d2;
                    if (!js_arith_to_float64(op1, &d1) ||
                        !js_arith_to_float64(op2, &d2))
                        goto sub_slow;
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    sp[-2] = js_float64(d1 - d2);
                    JS_X87_FPCW_RESTORE(fpcw);
                    sp--;
                } else {
                    goto sub_slow;
                }
                if (0) {
                sub_slow:
                    sf->cur_pc = pc;
                    if (js_binary_arith_slow(ctx, sp, OP_sub))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(mul)
            {
                JSValue op1, op2;
                double d;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    int32_t v1, v2;
                    int64_t r;
                    v1 = JS_VALUE_GET_INT(op1);
                    v2 = JS_VALUE_GET_INT(op2);
                    r = (int64_t)v1 * v2;
                    if (unlikely((int)r != r)) {
                        d = (double)r;
                        goto mul_fp_res;
                    }
                    /* need to test zero case for -0 result */
                    if (unlikely(r == 0 && (v1 | v2) < 0)) {
                        d = -0.0;
                        goto mul_fp_res;
                    }
                    sp[-2] = js_int32(r);
                    sp--;
                } else if (JS_VALUE_IS_BOTH_FLOAT(op1, op2)) {
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    d = JS_VALUE_GET_FLOAT64(op1) * JS_VALUE_GET_FLOAT64(op2);
                    JS_X87_FPCW_RESTORE(fpcw);
                mul_fp_res:
                    sp[-2] = js_float64(d);
                    sp--;
                } else if (JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op1)) ||
                           JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op2))) {
                    /* mixed int/float; the BOTH_FLOAT fast path above is unchanged */
                    double d1, d2;
                    if (!js_arith_to_float64(op1, &d1) ||
                        !js_arith_to_float64(op2, &d2))
                        goto mul_slow;
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    d = d1 * d2;
                    JS_X87_FPCW_RESTORE(fpcw);
                    goto mul_fp_res;
                } else {
                    goto mul_slow;
                }
                if (0) {
                mul_slow:
                    sf->cur_pc = pc;
                    if (js_binary_arith_slow(ctx, sp, OP_mul))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(div)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    int v1, v2;
                    v1 = JS_VALUE_GET_INT(op1);
                    v2 = JS_VALUE_GET_INT(op2);
                    sp[-2] = js_number((double)v1 / (double)v2);
                    sp--;
                } else if (JS_VALUE_IS_BOTH_FLOAT(op1, op2)) {
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    sp[-2] = js_number(JS_VALUE_GET_FLOAT64(op1) /
                                       JS_VALUE_GET_FLOAT64(op2));
                    JS_X87_FPCW_RESTORE(fpcw);
                    sp--;
                } else if (JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op1)) ||
                           JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(op2))) {
                    /* mixed int/float; the BOTH_FLOAT fast path above is unchanged */
                    double d1, d2;
                    if (!js_arith_to_float64(op1, &d1) ||
                        !js_arith_to_float64(op2, &d2))
                        goto div_slow;
                    JS_X87_FPCW_SAVE_AND_ADJUST(fpcw);
                    sp[-2] = js_number(d1 / d2);
                    JS_X87_FPCW_RESTORE(fpcw);
                    sp--;
                } else {
                    goto div_slow;
                }
                if (0) {
                div_slow:
                    sf->cur_pc = pc;
                    if (js_binary_arith_slow(ctx, sp, OP_div))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(mod)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    int v1, v2, r;
                    v1 = JS_VALUE_GET_INT(op1);
                    v2 = JS_VALUE_GET_INT(op2);
                    // We must avoid v2 = 0, v1 = INT32_MIN and v2 =
                    // -1 and the cases where the result is -0.
                    if (unlikely(v1 < 0 || v2 <= 0))
                        goto mod_slow;
                    r = v1 % v2;
                    sp[-2] = js_int32(r);
                    sp--;
                } else {
                    goto mod_slow;
                }
                if (0) {
                mod_slow:
                    sf->cur_pc = pc;
                    if (js_binary_arith_slow(ctx, sp, OP_mod))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(pow)
            sf->cur_pc = pc;
            if (js_binary_arith_slow(ctx, sp, OP_pow))
                OP_EXCEPTION();
            sp--;
        OP_END

        OP_HANDLER(plus)
            {
                JSValue op1;
                uint32_t tag;
                op1 = sp[-1];
                tag = JS_VALUE_GET_TAG(op1);
                if (tag == JS_TAG_INT || JS_TAG_IS_FLOAT64(tag)) {
                } else {
                    sf->cur_pc = pc;
                    if (js_unary_arith_slow(ctx, sp, OP_plus))
                        OP_EXCEPTION();
                }
            }
        OP_END
        OP_HANDLER(neg)
            {
                JSValue op1;
                uint32_t tag;
                int val;
                double d;
                op1 = sp[-1];
                tag = JS_VALUE_GET_TAG(op1);
                if (tag == JS_TAG_INT) {
                    val = JS_VALUE_GET_INT(op1);
                    /* Note: -0 cannot be expressed as integer */
                    if (unlikely(val == 0)) {
                        d = -0.0;
                        goto neg_fp_res;
                    }
                    if (unlikely(val == INT32_MIN)) {
                        d = -(double)val;
                        goto neg_fp_res;
                    }
                    sp[-1] = js_int32(-val);
                } else if (JS_TAG_IS_FLOAT64(tag)) {
                    d = -JS_VALUE_GET_FLOAT64(op1);
                neg_fp_res:
                    sp[-1] = js_float64(d);
                } else {
                    sf->cur_pc = pc;
                    if (js_unary_arith_slow(ctx, sp, OP_neg))
                        OP_EXCEPTION();
                }
            }
        OP_END
        OP_HANDLER(inc)
            {
                JSValue op1;
                int val;
                op1 = sp[-1];
                if (JS_VALUE_GET_TAG(op1) == JS_TAG_INT) {
                    val = JS_VALUE_GET_INT(op1);
                    if (unlikely(val == INT32_MAX))
                        goto inc_slow;
                    sp[-1] = js_int32(val + 1);
                } else {
                inc_slow:
                    sf->cur_pc = pc;
                    if (js_unary_arith_slow(ctx, sp, OP_inc))
                        OP_EXCEPTION();
                }
            }
        OP_END
        OP_HANDLER(dec)
            {
                JSValue op1;
                int val;
                op1 = sp[-1];
                if (JS_VALUE_GET_TAG(op1) == JS_TAG_INT) {
                    val = JS_VALUE_GET_INT(op1);
                    if (unlikely(val == INT32_MIN))
                        goto dec_slow;
                    sp[-1] = js_int32(val - 1);
                } else {
                dec_slow:
                    sf->cur_pc = pc;
                    if (js_unary_arith_slow(ctx, sp, OP_dec))
                        OP_EXCEPTION();
                }
            }
        OP_END
        OP_HANDLER(post_inc)
            {
                JSValue op1;
                int val;
                op1 = sp[-1];
                if (JS_VALUE_GET_TAG(op1) == JS_TAG_INT) {
                    val = JS_VALUE_GET_INT(op1);
                    if (unlikely(val == INT32_MAX))
                        goto post_inc_slow;
                    sp[0] = js_int32(val + 1);
                } else {
                post_inc_slow:
                    sf->cur_pc = pc;
                    if (js_post_inc_slow(ctx, sp, OP_post_inc))
                        OP_EXCEPTION();
                }
                sp++;
            }
        OP_END
        OP_HANDLER(post_dec)
            {
                JSValue op1;
                int val;
                op1 = sp[-1];
                if (JS_VALUE_GET_TAG(op1) == JS_TAG_INT) {
                    val = JS_VALUE_GET_INT(op1);
                    if (unlikely(val == INT32_MIN))
                        goto post_dec_slow;
                    sp[0] = js_int32(val - 1);
                } else {
                post_dec_slow:
                    sf->cur_pc = pc;
                    if (js_post_inc_slow(ctx, sp, OP_post_dec))
                        OP_EXCEPTION();
                }
                sp++;
            }
        OP_END
        OP_HANDLER(inc_loc)
            {
                int idx = *pc++;
                JSValue op1 = var_buf[idx];
                if (likely(JS_VALUE_GET_TAG(op1) == JS_TAG_INT)) {
                    int val = JS_VALUE_GET_INT(op1);
                    if (likely(val != INT32_MAX)) {
                        var_buf[idx] = js_int32(val + 1);
                        OP_EARLY_END;
                    }
                }
#if TAIL_CALL_DISPATCH
                __attribute__((musttail)) return js_vm_op_inc_loc_slow(JS_OP_ARGS);
#else
                sf->cur_pc = pc;
                op1 = js_dup(op1);
                if (js_unary_arith_slow(ctx, &op1 + 1, OP_inc))
                    OP_EXCEPTION();
                set_value(ctx, &var_buf[idx], op1);
#endif
            }
        OP_END
        OP_HANDLER(dec_loc)
            {
                int idx = *pc++;
                JSValue op1 = var_buf[idx];
                if (likely(JS_VALUE_GET_TAG(op1) == JS_TAG_INT)) {
                    int val = JS_VALUE_GET_INT(op1);
                    if (likely(val != INT32_MIN)) {
                        var_buf[idx] = js_int32(val - 1);
                        OP_EARLY_END;
                    }
                }
#if TAIL_CALL_DISPATCH
                __attribute__((musttail)) return js_vm_op_dec_loc_slow(JS_OP_ARGS);
#else
                sf->cur_pc = pc;
                op1 = js_dup(op1);
                if (js_unary_arith_slow(ctx, &op1 + 1, OP_dec))
                    OP_EXCEPTION();
                set_value(ctx, &var_buf[idx], op1);
#endif
            }
        OP_END
        OP_HANDLER(not)
            {
                JSValue op1;
                op1 = sp[-1];
                if (JS_VALUE_GET_TAG(op1) == JS_TAG_INT) {
                    sp[-1] = js_int32(~JS_VALUE_GET_INT(op1));
                } else {
                    sf->cur_pc = pc;
                    if (js_not_slow(ctx, sp))
                        OP_EXCEPTION();
                }
            }
        OP_END

        OP_HANDLER(shl)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    uint32_t v1, v2;
                    v1 = JS_VALUE_GET_INT(op1);
                    v2 = JS_VALUE_GET_INT(op2) & 0x1f;
                    sp[-2] = js_int32(v1 << v2);
                    sp--;
                } else {
                    sf->cur_pc = pc;
                    if (js_binary_logic_slow(ctx, sp, OP_shl))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(shr)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    uint32_t v2;
                    v2 = JS_VALUE_GET_INT(op2);
                    v2 &= 0x1f;
                    sp[-2] = js_uint32((uint32_t)JS_VALUE_GET_INT(op1) >> v2);
                    sp--;
                } else {
                    sf->cur_pc = pc;
                    if (js_shr_slow(ctx, sp))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(sar)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    uint32_t v2;
                    v2 = JS_VALUE_GET_INT(op2);
                    if (unlikely(v2 > 0x1f)) {
                        v2 &= 0x1f;
                    }
                    sp[-2] = js_int32((int)JS_VALUE_GET_INT(op1) >> v2);
                    sp--;
                } else {
                    sf->cur_pc = pc;
                    if (js_binary_logic_slow(ctx, sp, OP_sar))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(and)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    sp[-2] = js_int32(JS_VALUE_GET_INT(op1) & JS_VALUE_GET_INT(op2));
                    sp--;
                } else {
                    sf->cur_pc = pc;
                    if (js_binary_logic_slow(ctx, sp, OP_and))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(or)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    sp[-2] = js_int32(JS_VALUE_GET_INT(op1) | JS_VALUE_GET_INT(op2));
                    sp--;
                } else {
                    sf->cur_pc = pc;
                    if (js_binary_logic_slow(ctx, sp, OP_or))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END
        OP_HANDLER(xor)
            {
                JSValue op1, op2;
                op1 = sp[-2];
                op2 = sp[-1];
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {
                    sp[-2] = js_int32(JS_VALUE_GET_INT(op1) ^ JS_VALUE_GET_INT(op2));
                    sp--;
                } else {
                    sf->cur_pc = pc;
                    if (js_binary_logic_slow(ctx, sp, OP_xor))
                        OP_EXCEPTION();
                    sp--;
                }
            }
        OP_END


#define OP_CMP(name, binary_op, slow_call) \
        OP_HANDLER(name) \
            { \
                JSValue op1 = sp[-2]; \
                JSValue op2 = sp[-1]; \
                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) { \
                    sp[-2] = js_bool(JS_VALUE_GET_INT(op1) binary_op JS_VALUE_GET_INT(op2)); \
                    sp--; \
                } else { \
                    sf->cur_pc = pc; \
                    if (slow_call) \
                        OP_EXCEPTION(); \
                    sp--; \
                } \
            } \
        OP_END

            OP_CMP(lt, <, js_relational_slow(ctx, sp, OP_lt))
            OP_CMP(lte, <=, js_relational_slow(ctx, sp, OP_lte))
            OP_CMP(gt, >, js_relational_slow(ctx, sp, OP_gt))
            OP_CMP(gte, >=, js_relational_slow(ctx, sp, OP_gte))
            OP_CMP(eq, ==, js_eq_slow(ctx, sp, 0))
            OP_CMP(neq, !=, js_eq_slow(ctx, sp, 1))
            OP_CMP(strict_eq, ==, js_strict_eq_slow(ctx, sp, 0))
            OP_CMP(strict_neq, !=, js_strict_eq_slow(ctx, sp, 1))
#undef OP_CMP

        OP_HANDLER(in)
            sf->cur_pc = pc;
            if (js_operator_in(ctx, sp))
                OP_EXCEPTION();
            sp--;
        OP_END
        OP_HANDLER(private_in)
            if (js_operator_private_in(ctx, sp))
                OP_EXCEPTION();
            sp--;
        OP_END
        OP_HANDLER(instanceof)
            sf->cur_pc = pc;
            if (js_operator_instanceof(ctx, sp))
                OP_EXCEPTION();
            sp--;
        OP_END
        OP_HANDLER(typeof)
            {
                JSValue op1;
                JSAtom atom;

                op1 = sp[-1];
                atom = js_operator_typeof(ctx, op1);
                JS_FreeValue(ctx, op1);
                sp[-1] = JS_AtomToString(ctx, atom);
            }
        OP_END
        OP_HANDLER(delete)
            sf->cur_pc = pc;
            if (js_operator_delete(ctx, sp))
                OP_EXCEPTION();
            sp--;
        OP_END
        OP_HANDLER(delete_var)
            {
                JSAtom atom;
                int ret;

                atom = get_u32(pc);
                pc += 4;

                sf->cur_pc = pc;
                ret = JS_DeleteGlobalVar(ctx, atom);
                if (unlikely(ret < 0))
                    OP_EXCEPTION();
                *sp++ = js_bool(ret);
            }
        OP_END

        OP_HANDLER(to_object)
            if (JS_VALUE_GET_TAG(sp[-1]) != JS_TAG_OBJECT) {
                JSValue ret_val;
                sf->cur_pc = pc;
                ret_val = JS_ToObject(ctx, sp[-1]);
                if (JS_IsException(ret_val))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = ret_val;
            }
        OP_END

        OP_HANDLER(to_propkey)
            switch (JS_VALUE_GET_TAG(sp[-1])) {
            case JS_TAG_INT:
            case JS_TAG_STRING:
            case JS_TAG_SYMBOL:
                break;
            default: {
                JSValue ret_val;
                sf->cur_pc = pc;
                ret_val = JS_ToPropertyKey(ctx, sp[-1]);
                if (JS_IsException(ret_val))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = ret_val;
                break;
            }
            }
        OP_END

        OP_HANDLER(to_propkey2)
            /* must be tested first */
            if (unlikely(JS_IsUndefined(sp[-2]) || JS_IsNull(sp[-2]))) {
                JS_ThrowTypeError(ctx, "value has no property");
                OP_EXCEPTION();
            }
            switch (JS_VALUE_GET_TAG(sp[-1])) {
            case JS_TAG_INT:
            case JS_TAG_STRING:
            case JS_TAG_SYMBOL:
                break;
            default: {
                JSValue ret_val;
                sf->cur_pc = pc;
                ret_val = JS_ToPropertyKey(ctx, sp[-1]);
                if (JS_IsException(ret_val))
                    OP_EXCEPTION();
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = ret_val;
                break;
            }
            }
        OP_END
#define OP_WITH_DEF(name, with_op) \
        OP_HANDLER(name) \
 \
            { \
                JSAtom atom; \
                int32_t diff; \
                JSValue obj, val; \
                int ret, is_with; \
                atom = get_u32(pc); \
                diff = get_u32(pc + 4); \
                is_with = pc[8]; \
                pc += 9; \
                sf->cur_pc = pc; \
 \
                obj = sp[-1]; \
                ret = JS_HasProperty(ctx, obj, atom); \
                if (unlikely(ret < 0)) \
                    OP_EXCEPTION(); \
                if (ret) { \
                    if (is_with) { \
                        ret = js_has_unscopable(ctx, obj, atom); \
                        if (unlikely(ret < 0)) \
                            OP_EXCEPTION(); \
                        if (ret) \
                            goto no_with_ ## name; \
                    } \
                    switch (with_op) { \
                    case OP_with_get_var: \
                        ret = JS_HasProperty(ctx, obj, atom); \
                        if (unlikely(ret < 0)) \
                            OP_EXCEPTION(); \
 \
                        if (ret == 0) { \
                            if (is_strict_mode(ctx)) { \
                                JS_ThrowReferenceErrorNotDefined(ctx, atom); \
                                OP_EXCEPTION(); \
                            } \
                            val = JS_UNDEFINED; \
                        } else { \
                            val = JS_GetProperty(ctx, obj, atom); \
                            if (unlikely(JS_IsException(val))) \
                                OP_EXCEPTION(); \
                        } \
                        set_value(ctx, &sp[-1], val); \
                        break; \
                    case OP_with_put_var: \
                        /* XXX: check if strict mode */ \
                        ret = JS_SetPropertyInternal(ctx, obj, atom, sp[-2], \
                                                     JS_PROP_THROW_STRICT); \
                        JS_FreeValue(ctx, sp[-1]); \
                        sp -= 2; \
                        if (unlikely(ret < 0)) \
                            OP_EXCEPTION(); \
                        break; \
                    case OP_with_delete_var: \
                        ret = JS_DeleteProperty(ctx, obj, atom, 0); \
                        if (unlikely(ret < 0)) \
                            OP_EXCEPTION(); \
                        JS_FreeValue(ctx, sp[-1]); \
                        sp[-1] = js_bool(ret); \
                        break; \
                    case OP_with_make_ref: \
                        /* produce a pair object/propname on the stack */ \
                        *sp++ = JS_AtomToValue(ctx, atom); \
                        break; \
                    case OP_with_get_ref: \
                        /* produce a pair object/method on the stack */ \
                        ret = JS_HasProperty(ctx, obj, atom); \
                        if (unlikely(ret < 0)) \
                            OP_EXCEPTION(); \
                        if (ret == 0) { \
                            if (is_strict_mode(ctx)) { \
                                JS_ThrowReferenceErrorNotDefined(ctx, atom); \
                                OP_EXCEPTION(); \
                            } \
                            val = JS_UNDEFINED; \
                        } else { \
                            val = JS_GetProperty(ctx, obj, atom); \
                            if (unlikely(JS_IsException(val))) \
                                OP_EXCEPTION(); \
                        } \
                        *sp++ = val; \
                        break; \
                    case OP_with_get_ref_undef: \
                        /* produce a pair undefined/function on the stack */ \
                        val = JS_GetProperty(ctx, obj, atom); \
                        if (unlikely(JS_IsException(val))) \
                            OP_EXCEPTION(); \
                        JS_FreeValue(ctx, sp[-1]); \
                        sp[-1] = JS_UNDEFINED; \
                        *sp++ = val; \
                        break; \
                    } \
                    pc += diff - 5; \
                } else { \
                no_with_ ## name: \
                    /* if not jumping, drop the object argument */ \
                    JS_FreeValue(ctx, sp[-1]); \
                    sp--; \
                } \
            } \
        OP_END
        OP_WITH_DEF(with_get_var, OP_with_get_var)
        OP_WITH_DEF(with_put_var, OP_with_put_var)
        OP_WITH_DEF(with_delete_var, OP_with_delete_var)
        OP_WITH_DEF(with_make_ref, OP_with_make_ref)
        OP_WITH_DEF(with_get_ref, OP_with_get_ref)
        OP_WITH_DEF(with_get_ref_undef, OP_with_get_ref_undef)
#undef OP_WITH_DEF

        OP_HANDLER(await)
            OP_DONE_GENERATOR(js_int32(FUNC_RET_AWAIT));
        OP_END_NORET
        OP_HANDLER(yield)
            OP_DONE_GENERATOR(js_int32(FUNC_RET_YIELD));
        OP_END_NORET
        OP_HANDLER(yield_star)
            OP_DONE_GENERATOR(js_int32(FUNC_RET_YIELD_STAR));
        OP_END_NORET
        OP_HANDLER(async_yield_star)
            OP_DONE_GENERATOR(js_int32(FUNC_RET_YIELD_STAR));
        OP_END_NORET
        OP_HANDLER(return_async)
            OP_DONE_GENERATOR(JS_UNDEFINED);
        OP_END_NORET
        OP_HANDLER(initial_yield)
            OP_DONE_GENERATOR(JS_UNDEFINED);
        OP_END_NORET

        OP_HANDLER(nop)
        OP_END
        OP_HANDLER(is_undefined_or_null)
            if (JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_UNDEFINED ||
                JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_NULL) {
                sp[-1] = JS_TRUE;
            } else {
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = JS_FALSE;
            }
        OP_END
        OP_HANDLER(is_undefined)
            if (JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_UNDEFINED) {
                sp[-1] = JS_TRUE;
            } else {
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = JS_FALSE;
            }
        OP_END
        OP_HANDLER(is_null)
            if (JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_NULL) {
                sp[-1] = JS_TRUE;
            } else {
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = JS_FALSE;
            }
        OP_END
        OP_HANDLER(typeof_is_undefined)
            {
                bool res = (js_operator_typeof(ctx, sp[-1]) == JS_ATOM_undefined);
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = js_bool(res);
            }
        OP_END
        OP_HANDLER(typeof_is_function)
            {
                bool res = (js_operator_typeof(ctx, sp[-1]) == JS_ATOM_function);
                JS_FreeValue(ctx, sp[-1]);
                sp[-1] = js_bool(res);
            }
        OP_END
        OP_HANDLER_INVALID()
            JS_ThrowInternalError(ctx, "invalid opcode: pc=%u opcode=0x%02x",
                                  (int)(pc - b->byte_code_buf - 1), (unsigned)pc[-1]);
            OP_EXCEPTION();
        OP_END_NORET
