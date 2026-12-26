/*******************************************************************************
 * Copyright 2018 MINRES Technologies GmbH
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *******************************************************************************/
/*
 * delegate.h according https://codereview.stackexchange.com/questions/14730/impossibly-fast-delegate-in-c11
 */

#ifndef UTIL_DELEGATE_H
#define UTIL_DELEGATE_H

#include <cassert>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

/**
 * @brief The SystemC Components library (SCC) common utilities.
 *
 * \ingroup scc-common
 */
/**@{*/
//! @brief SCC common utilities
namespace util {
template <typename T> class delegate;
/**
 * @brief A fast alternative to std::function with improved performance.
 *
 * The delegate class is a template class that allows to call functions, member functions, and lambda expressions as delegates.
 * It does not provide ownership handling and lifetime management. The using function needs to make sure that the object and method pointers
 * are valid.
 *
 * @tparam R The return type of the delegate.
 * @tparam A The argument types of the delegate.
 *
 */
template <class R, class... A> class delegate<R(A...)> {
    using stub_ptr_type = R (*)(void*, A&&...);

    delegate(void* const o, stub_ptr_type const m) noexcept
    : object_ptr(o)
    , stub_ptr(m) {}

public:
    delegate() = default;

    delegate(delegate const&) = default;

    delegate(delegate&&) = default;

    delegate(::std::nullptr_t const) noexcept
    : delegate() {}

    template <class C, typename = typename ::std::enable_if<::std::is_class<C>{}>::type>
    explicit delegate(C const* const o) noexcept
    : object_ptr(const_cast<C*>(o)) {}

    template <class C, typename = typename ::std::enable_if<::std::is_class<C>{}>::type>
    explicit delegate(C const& o) noexcept
    : object_ptr(const_cast<C*>(&o)) {}

    template <class C> delegate(C* const object_ptr, R (C::*const method_ptr)(A...)) { *this = from(object_ptr, method_ptr); }

    template <class C> delegate(C* const object_ptr, R (C::*const method_ptr)(A...) const) { *this = from(object_ptr, method_ptr); }

    template <class C> delegate(C& object, R (C::*const method_ptr)(A...)) { *this = from(object, method_ptr); }

    template <class C> delegate(C const& object, R (C::*const method_ptr)(A...) const) { *this = from(object, method_ptr); }

    template <typename T, typename = typename ::std::enable_if<!::std::is_same<delegate, typename ::std::decay<T>::type>::value>::type>
    delegate(T&& f)
    : store(operator new(sizeof(typename ::std::decay<T>::type)), functor_deleter<typename ::std::decay<T>::type>)
    , store_size(sizeof(typename ::std::decay<T>::type)) {
        using functor_type = typename ::std::decay<T>::type;
        new(store.get()) functor_type(::std::forward<T>(f));
        object_ptr = store.get();
        stub_ptr = functor_stub<functor_type>;
        deleter = deleter_stub<functor_type>;
    }

    delegate& operator=(delegate const&) = default;

    delegate& operator=(delegate&&) = default;

    template <class C> delegate& operator=(R (C::*const rhs)(A...)) { return *this = from(static_cast<C*>(object_ptr), rhs); }

    template <class C> delegate& operator=(R (C::*const rhs)(A...) const) { return *this = from(static_cast<C const*>(object_ptr), rhs); }

    template <typename T, typename = typename ::std::enable_if<!::std::is_same<delegate, typename ::std::decay<T>::type>::value>::type>
    delegate& operator=(T&& f) {
        using functor_type = typename ::std::decay<T>::type;

        if((sizeof(functor_type) > store_size) || store.use_count() != 1) {
            store.reset(operator new(sizeof(functor_type)), functor_deleter<functor_type>);
            store_size = sizeof(functor_type);
        } else {
            deleter(store.get());
        }

        new(store.get()) functor_type(::std::forward<T>(f));

        object_ptr = store.get();

        stub_ptr = functor_stub<functor_type>;

        deleter = deleter_stub<functor_type>;

        return *this;
    }

    template <R (*const FUNCTION_PTR)(A...)> static delegate from() noexcept { return {nullptr, function_stub<FUNCTION_PTR>}; }

    template <class C, R (C::*const METHOD_PTR)(A...)> static delegate from(C* const object_ptr) noexcept {
        return {object_ptr, method_stub<C, METHOD_PTR>};
    }

    template <class C, R (C::*const METHOD_PTR)(A...) const> static delegate from(C const* const object_ptr) noexcept {
        return {const_cast<C*>(object_ptr), const_method_stub<C, METHOD_PTR>};
    }

    template <class C, R (C::*const METHOD_PTR)(A...)> static delegate from(C& object) noexcept {
        return {&object, method_stub<C, METHOD_PTR>};
    }

    template <class C, R (C::*const METHOD_PTR)(A...) const> static delegate from(C const& object) noexcept {
        return {const_cast<C*>(&object), const_method_stub<C, METHOD_PTR>};
    }

    template <typename T> static delegate from(T&& f) { return ::std::forward<T>(f); }

    static delegate from(R (*const function_ptr)(A...)) { return function_ptr; }

    template <class C> using member_pair = ::std::pair<C* const, R (C::*const)(A...)>;

    template <class C> using const_member_pair = ::std::pair<C const* const, R (C::*const)(A...) const>;

    template <class C> static delegate from(C* const object_ptr, R (C::*const method_ptr)(A...)) {
        return member_pair<C>(object_ptr, method_ptr);
    }

    template <class C> static delegate from(C const* const object_ptr, R (C::*const method_ptr)(A...) const) {
        return const_member_pair<C>(object_ptr, method_ptr);
    }

    template <class C> static delegate from(C& object, R (C::*const method_ptr)(A...)) { return member_pair<C>(&object, method_ptr); }

    template <class C> static delegate from(C const& object, R (C::*const method_ptr)(A...) const) {
        return const_member_pair<C>(&object, method_ptr);
    }

    void reset() {
        stub_ptr = nullptr;
        store.reset();
    }

    void reset_stub() noexcept { stub_ptr = nullptr; }

    void swap(delegate& other) noexcept { ::std::swap(*this, other); }

    bool operator==(delegate const& rhs) const noexcept { return (object_ptr == rhs.object_ptr) && (stub_ptr == rhs.stub_ptr); }

    bool operator!=(delegate const& rhs) const noexcept { return !operator==(rhs); }

    bool operator<(delegate const& rhs) const noexcept {
        return (object_ptr < rhs.object_ptr) || ((object_ptr == rhs.object_ptr) && (stub_ptr < rhs.stub_ptr));
    }

    bool operator==(::std::nullptr_t const) const noexcept { return !stub_ptr; }

    bool operator!=(::std::nullptr_t const) const noexcept { return stub_ptr; }

    explicit operator bool() const noexcept { return stub_ptr; }

    R operator()(A... args) const {
        //  assert(stub_ptr);
        return stub_ptr(object_ptr, ::std::forward<A>(args)...);
    }

private:
    friend struct ::std::hash<delegate>;

    using deleter_type = void (*)(void*);

    void* object_ptr{nullptr};
    stub_ptr_type stub_ptr{nullptr};

    deleter_type deleter{};

    ::std::shared_ptr<void> store;
    ::std::size_t store_size{0};

    template <class T> static void functor_deleter(void* const p) {
        static_cast<T*>(p)->~T();

        operator delete(p);
    }

    template <class T> static void deleter_stub(void* const p) { static_cast<T*>(p)->~T(); }

    template <R (*FUNCTION_PTR)(A...)> static R function_stub(void* const, A&&... args) { return FUNCTION_PTR(::std::forward<A>(args)...); }

    template <class C, R (C::*METHOD_PTR)(A...)> static R method_stub(void* const object_ptr, A&&... args) {
        return (static_cast<C*>(object_ptr)->*METHOD_PTR)(::std::forward<A>(args)...);
    }

    template <class C, R (C::*METHOD_PTR)(A...) const> static R const_method_stub(void* const object_ptr, A&&... args) {
        return (static_cast<C const*>(object_ptr)->*METHOD_PTR)(::std::forward<A>(args)...);
    }

    template <typename> struct is_member_pair : std::false_type {};

    template <class C> struct is_member_pair<::std::pair<C* const, R (C::*const)(A...)>> : std::true_type {};

    template <typename> struct is_const_member_pair : std::false_type {};

    template <class C> struct is_const_member_pair<::std::pair<C const* const, R (C::*const)(A...) const>> : std::true_type {};

    template <typename T>
    static typename ::std::enable_if<!(is_member_pair<T>{} || is_const_member_pair<T>{}), R>::type functor_stub(void* const object_ptr,
                                                                                                                A&&... args) {
        return (*static_cast<T*>(object_ptr))(::std::forward<A>(args)...);
    }

    template <typename T>
    static typename ::std::enable_if<is_member_pair<T>{} || is_const_member_pair<T>{}, R>::type functor_stub(void* const object_ptr,
                                                                                                             A&&... args) {
        return (static_cast<T*>(object_ptr)->first->*static_cast<T*>(object_ptr)->second)(::std::forward<A>(args)...);
    }
};
} // namespace util
/**@}*/

// Standard hash may be specialized for user-defined types.
// NOLINTBEGIN(bugprone-std-namespace-modification)
namespace std {
template <typename R, typename... A> struct hash<util::delegate<R(A...)>> {
    size_t operator()(util::delegate<R(A...)> const& d) const noexcept {
        auto const seed(hash<void*>()(d.object_ptr));

        return hash<typename util::delegate<R(A...)>::stub_ptr_type>()(d.stub_ptr) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
};
} // namespace std
// NOLINTEND(bugprone-std-namespace-modification)

#endif /* SC_COMPONENTS_INCL_UTIL_DELEGATE_H_ */
