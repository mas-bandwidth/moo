// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
#include "moo.h"

#include "lapi.h"
#include "lgc.h"
#include "lmem.h"
#include "lobject.h"
#include "lstate.h"
#include "ltable.h"
#include "moo_number.h"


uint64_t moo_objectseq(lua_State* L, int idx)
{
    const TValue* o = luaA_toobject(L, idx);
    return o && iscollectable(o) ? gcvalue(o)->gch.gcseq : 0;
}

int moo_fromdoublebits(uint64_t bits, int64_t* out)
{
    return moo_numfromdoublebits(bits, out);
}

int moo_fromfloatbits(uint32_t bits, int64_t* out)
{
    return moo_numfromfloatbits(bits, out);
}

uint64_t moo_todoublebits(int64_t n)
{
    return moo_numtodoublebits(n);
}

uint32_t moo_tofloatbits(int64_t n)
{
    return moo_numtofloatbits(n);
}

namespace
{

uint64_t digestMix(uint64_t word)
{
    word ^= word >> 30;
    word *= UINT64_C(0xbf58476d1ce4e5b9);
    word ^= word >> 27;
    word *= UINT64_C(0x94d049bb133111eb);
    return word ^ (word >> 31);
}

struct Digest
{
    uint64_t state = UINT64_C(0x6d6f6f2d766d0001); // scheme 1

    void word(uint64_t value)
    {
        state = (state ^ (value + UINT64_C(0x9e3779b97f4a7c15))) * UINT64_C(0x100000001b3);
        state ^= state >> 32;
    }

    void bytes(const char* data, size_t count)
    {
        word(count);
        const auto* next = reinterpret_cast<const unsigned char*>(data);
        while (count >= 8)
        {
            word(uint64_t(next[0]) | (uint64_t(next[1]) << 8) | (uint64_t(next[2]) << 16) | (uint64_t(next[3]) << 24) |
                 (uint64_t(next[4]) << 32) | (uint64_t(next[5]) << 40) | (uint64_t(next[6]) << 48) | (uint64_t(next[7]) << 56));
            next += 8;
            count -= 8;
        }
        if (count != 0)
        {
            uint64_t tail = 0;
            for (size_t i = 0; i < count; ++i)
                tail |= uint64_t(next[i]) << (8 * i);
            word(tail);
        }
    }

    template<typename T>
    void ref(const T* object)
    {
        // No allocation is assigned UINT64_MAX. The main thread is sequence 0.
        word(object ? object->gcseq : UINT64_MAX);
    }

    void ref(const GCObject* object)
    {
        ref(object ? &object->gch : nullptr);
    }

    void value(const TValue& item)
    {
        word(uint64_t(ttype(&item)));
        switch (ttype(&item))
        {
        case LUA_TNIL:
            break;
        case LUA_TBOOLEAN:
            word(uint64_t(bvalue(&item)));
            break;
        case LUA_TNUMBER:
            word(uint64_t(nvalue(&item)));
            break;
        case LUA_TINTEGER:
            word(uint64_t(lvalue(&item)));
            break;
        case LUA_TLIGHTUSERDATA:
            word(uint64_t(lightuserdatatag(&item)));
            // The VM's generic-for cursor is an integer carried in the pointer field.
            // Other light userdata are opaque embedder data, for which only the tag is modeled.
            if (lightuserdatatag(&item) == LU_TAG_ITERATOR)
                word(uintptr_t(pvalue(&item)));
            break;
        default:
            if (iscollectable(&item) && ttype(&item) != LUA_TDEADKEY)
                ref(gcvalue(&item));
            break;
        }
    }

    void vec3(fixVec3 v)
    {
        word(uint64_t(v.x));
        word(uint64_t(v.y));
        word(uint64_t(v.z));
    }

    void quat(fixQuat q)
    {
        vec3(q.v);
        word(uint64_t(q.s));
    }

    void wide(MooWideLimbs bits)
    {
        word(bits.lo);
        word(bits.hi);
    }
};

void digestTable(Digest& out, const LuaTable& table, bool includeDeletedKeys)
{
    out.ref(table.metatable);
    out.word(table.readonly);
    out.word(table.safeenv);
    out.word(uint64_t(table.lastfree));
    out.word(uint64_t(table.sizearray));
    for (int i = 0; i < table.sizearray; ++i)
        out.value(table.array[i]);

    // Read physical node slots in their effective next()/pairs() order, including holes.
    int nodes = table.node == &luaH_dummynode ? 0 : sizenode(&table);
    out.word(uint64_t(nodes));
    for (int i = 0; i < nodes; ++i)
    {
        const LuaNode& node = table.node[i];
        out.word(uint64_t(node.key.next));
        out.value(node.val);

        // Without includeDeletedKeys no deleted object's identity is read. With it, a
        // deleted key still holds a valid reference until removeentry tags it dead.
        if (ttisnil(&node.val) && node.key.tt >= LUA_TSTRING && (!includeDeletedKeys || node.key.tt == LUA_TDEADKEY))
        {
            out.word(node.key.tt);
            if (includeDeletedKeys)
            {
                // The address may have been reused. Read only the sequence saved before sweep.
                uint64_t sequence;
                memcpy(&sequence, &node.val.value, sizeof(sequence));
                out.word(sequence);
            }
            continue;
        }

        TValue key;
        key.tt = int(node.key.tt);
        // No value or extra bits are defined for a nil key. The only extra field
        // inspected by Digest::value belongs to light userdata.
        if (key.tt != LUA_TNIL)
            key.value = node.key.value;
        if (key.tt == LUA_TLIGHTUSERDATA)
            key.extra[0] = node.key.extra[0];
        out.value(key);
    }
}

void digestClosure(Digest& out, const Closure& closure)
{
    out.ref(closure.env);
    out.word(closure.isC);
    out.word(closure.stacksize);
    out.word(closure.preload);
    out.word(closure.nupvalues);
    if (closure.isC)
    {
        out.ref(closure.c.debugname);
        out.word(closure.c.cont != nullptr);
        for (int i = 0; i < closure.nupvalues; ++i)
            out.value(closure.c.upvals[i]);
    }
    else
    {
        out.ref(closure.l.p);
        for (int i = 0; i < closure.nupvalues; ++i)
            out.value(closure.l.uprefs[i]);
    }
}

void digestProto(Digest& out, const Proto& proto)
{
    out.ref(proto.source);
    out.ref(proto.debugname);
    out.word(uint64_t(proto.bytecodeid));
    out.word(proto.nups);
    out.word(proto.numparams);
    out.word(proto.is_vararg);
    out.word(proto.maxstacksize);
    out.word(proto.flags);
    out.word(uint64_t(proto.sizecode));
    for (int i = 0; i < proto.sizecode; ++i)
        out.word(proto.code[i]);
    out.word(uint64_t(proto.sizek));
    for (int i = 0; i < proto.sizek; ++i)
        out.value(proto.k[i]);
    out.word(uint64_t(proto.sizep));
    for (int i = 0; i < proto.sizep; ++i)
        out.ref(proto.p[i]);
}

void digestThread(Digest& out, const lua_State& thread)
{
    out.ref(thread.gt);
    out.ref(thread.namecall);
    out.ref(thread.finalizers);
    out.word(thread.status);
    out.word(thread.activememcat);
    out.word(thread.nCcalls);
    out.word(thread.baseCcalls);
    out.word(uint64_t(thread.stacksize));
    out.word(uint64_t(thread.size_ci));

    // A failed coroutine allocation can leave its GC block with no stack.
    if (!thread.stack)
        return;

    out.word(uint64_t(thread.base - thread.stack));
    out.word(uint64_t(thread.top - thread.stack));
    for (const TValue* entry = thread.stack; entry != thread.top; ++entry)
        out.value(*entry);

    // Base CallInfo is a sentinel; its nresults, flags and savedpc slots are undefined.
    out.word(uint64_t(thread.ci - thread.base_ci));
    out.word(uint64_t(thread.base_ci->top - thread.stack));
    for (const CallInfo* ci = thread.base_ci + 1; ci <= thread.ci; ++ci)
    {
        out.word(uint64_t(ci->func - thread.stack));
        out.word(uint64_t(ci->base - thread.stack));
        out.word(uint64_t(ci->top - thread.stack));
        out.word(uint64_t(ci->nresults));
        out.word(ci->flags);
        out.ref(ci->p);
        if (ci->p)
            out.word(ci->savedpc ? uint64_t(ci->savedpc - ci->p->code) : UINT64_MAX);
        else if (ci->flags & LUA_CALLINFO_PCALL)
            out.word(uint64_t(ci->errfunc));
    }

    // This order and the slots identify which stack values share upvalue cells.
    for (const UpVal* up = thread.openupval; up; up = up->u.open.threadnext)
    {
        out.ref(up);
        out.word(uint64_t(up->v - thread.stack));
    }
    out.ref(static_cast<const UpVal*>(nullptr));
}

void digestObject(Digest& out, const GCObject& object, bool includeDeletedKeys)
{
    switch (object.gch.tt)
    {
    case LUA_TSTRING:
        // Only the intern table can distinguish finished strings from abandoned
        // luaL_Strbuf storage, whose unused bytes have never been initialized.
        out.word(object.ts.len);
        break;
    case LUA_TTABLE:
        digestTable(out, object.h, includeDeletedKeys);
        break;
    case LUA_TFUNCTION:
        digestClosure(out, object.cl);
        break;
    case LUA_TUSERDATA:
        out.word(object.u.tag);
        out.word(uint64_t(object.u.len));
        out.ref(object.u.metatable);
        break;
    case LUA_TTHREAD:
        digestThread(out, object.th);
        break;
    case LUA_TBUFFER:
        out.bytes(object.buf.data, object.buf.len);
        break;
    case LUA_TPROTO:
        digestProto(out, object.p);
        break;
    case LUA_TUPVAL:
        out.word(upisopen(&object.uv));
        out.value(*object.uv.v);
        break;
    case LUA_TVEC2:
        out.word(uint64_t(object.v2.x));
        out.word(uint64_t(object.v2.y));
        break;
    case LUA_TVEC3:
        out.vec3(moo_vec3_payload(&object.v3));
        break;
    case LUA_TQUAT:
        out.quat(moo_quat_payload(&object.q));
        break;
    case LUA_TTRANSFORM:
        out.vec3(object.tf.p);
        out.quat(object.tf.q);
        break;
    case LUA_TMAT3:
        out.vec3(object.m3.cx);
        out.vec3(object.m3.cy);
        out.vec3(object.m3.cz);
        break;
    case LUA_TPLANE:
        out.vec3(object.pl.normal);
        out.word(uint64_t(object.pl.offset));
        break;
    case LUA_TAABB:
        out.vec3(object.ab.lower);
        out.vec3(object.ab.upper);
        break;
    case LUA_TFIX30:
        out.word(uint64_t(object.f30.raw));
        break;
    case LUA_TWIDE:
        out.wide(object.wd.w);
        break;
    case LUA_TPOSWIDE:
        out.wide(object.pw.x);
        out.wide(object.pw.y);
        out.wide(object.pw.z);
        break;
    case LUA_TWORLDTRANSFORMWIDE:
        out.wide(object.tw.px);
        out.wide(object.tw.py);
        out.wide(object.tw.pz);
        out.quat(object.tw.q);
        break;
    case LUA_TAABBWIDE:
        out.wide(object.bw.lx);
        out.wide(object.bw.ly);
        out.wide(object.bw.lz);
        out.wide(object.bw.ux);
        out.wide(object.bw.uy);
        out.wide(object.bw.uz);
        break;
    case LUA_TTIME:
        out.word(uint64_t(object.tm.t));
        break;
    }
}

struct HeapDigest
{
    const global_State* global;
    bool includeDeletedKeys;
    uint64_t count = 0;
    uint64_t sum = 0;
    uint64_t combined = 0;
    bool active = false;

    static bool visit(void* context, lua_Page*, GCObject* object)
    {
        HeapDigest& heap = *static_cast<HeapDigest*>(context);
        Digest record;
        record.ref(object);
        record.word(object->gch.tt);
        record.word(object->gch.marked);
        record.word(object->gch.memcat);

        // Sweep can free an outgoing reference of a dead object before visiting its owner.
        // The dead object's identity and mark state are still valid.
        if (!isdead(heap.global, object))
        {
            if (object->gch.tt == LUA_TTHREAD && object->th.isactive)
                heap.active = true;
            else
                digestObject(record, *object, heap.includeDeletedKeys);
        }

        // Object IDs are inside each record. The outer reduction is order-independent
        // so physical traversal order of allocator pages is immaterial to the digest.
        uint64_t contribution = digestMix(record.state);
        ++heap.count;
        heap.sum += contribution;
        heap.combined ^= digestMix(contribution + UINT64_C(0xd6e8feb86659fd93));
        return false; // leave the allocator page untouched
    }
};

void digestMarkQueue(Digest& out, const GCObject* object)
{
    while (object)
    {
        out.ref(object);
        switch (object->gch.tt)
        {
        case LUA_TTABLE:
            object = object->h.gclist;
            break;
        case LUA_TFUNCTION:
            object = object->cl.gclist;
            break;
        case LUA_TTHREAD:
            object = object->th.gclist;
            break;
        case LUA_TPROTO:
            object = object->p.gclist;
            break;
        case LUA_TCLASS:
            object = object->lclass.gclist;
            break;
        case LUA_TOBJECT:
            object = object->lobject.gclist;
            break;
        default:
            object = nullptr;
            break;
        }
    }
    out.ref(object);
}

moo_StateDigestStatus stateDigest(lua_State* thread, uint64_t* digest, bool includeDeletedKeys)
{
    if (!thread || !digest)
        return MOO_STATE_DIGEST_INVALID;
    const global_State* global = thread->global;
    if (thread->isactive || global->mainthread->isactive || global->dtorqueue)
        return MOO_STATE_DIGEST_INVALID;

    Digest out;
    out.ref(thread);
    out.word(global->rngstate);
    out.word(global->randomseed);
    out.word(global->gcseq);
    out.word(global->mootempfence);
    out.word(global->currentwhite);
    out.word(global->gcstate);
    out.word(global->GCthreshold);
    out.word(global->totalbytes);
    out.word(uint64_t(global->gcgoal));
    out.word(uint64_t(global->gcstepmul));
    out.word(uint64_t(global->gcstepsize));
    out.word(global->gcstats.triggertermpos);
    out.word(uint64_t(global->gcstats.triggerintegral));
    for (int32_t term : global->gcstats.triggerterms)
        out.word(uint64_t(term));
    out.word(global->gcstats.starttotalsizebytes);
    out.word(global->gcstats.atomicstarttotalsizebytes);
    out.word(global->gcstats.endtotalsizebytes);
    out.word(global->gcstats.heapgoalsizebytes);
    digestMarkQueue(out, global->gray);
    digestMarkQueue(out, global->grayagain);
    digestMarkQueue(out, global->weak);
    for (const LuaTable* table : global->mt)
        out.ref(table);
    out.value(global->registry);
    out.value(global->weakregistry);
    out.word(uint64_t(global->registryfree));
    out.word(uint64_t(global->weakregistryfree));
    out.word(uint64_t(global->weakregistrytop));
    out.word(global->strt.nuse);
    out.word(uint64_t(global->strt.size));
    for (int i = 0; i < global->strt.size; ++i)
    {
        for (const TString* string = global->strt.hash[i]; string; string = string->next)
        {
            out.ref(string);
            out.bytes(string->data, string->len);
        }
        out.ref(static_cast<const TString*>(nullptr));
    }

    // The main thread is allocated with global_State, outside the GC pages.
    digestThread(out, *global->mainthread);
    HeapDigest heap{global, includeDeletedKeys};
    luaM_visitgco(thread, &heap, HeapDigest::visit);
    if (heap.active)
        return MOO_STATE_DIGEST_INVALID;
    out.word(heap.count);
    out.word(heap.sum);
    out.word(heap.combined);
    *digest = digestMix(out.state);
    return MOO_STATE_DIGEST_PARTIAL;
}

} // namespace

moo_StateDigestStatus moo_statedigest(lua_State* thread, uint64_t* digest)
{
    return stateDigest(thread, digest, false);
}

moo_StateDigestStatus moo_statedigest_deletedkeys(lua_State* thread, uint64_t* digest)
{
    return stateDigest(thread, digest, true);
}
