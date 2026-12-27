// Lo que usa este arbol y no tiene la libc++ del NDK (r28: std::atomic_ref). CMakeLists.txt lo incluye a la fuerza en
// Android; con una libc++ que ya lo tenga no hace nada.
#pragma once
#if defined(__ANDROID__) && defined(__cplusplus)
#include <version>
#include <atomic>
#if !defined(__cpp_lib_atomic_ref)
#include <cstddef>
#include <type_traits>
namespace std {
template <class T>
struct atomic_ref {
  using value_type = remove_cv_t<T>;
  static constexpr size_t required_alignment = sizeof(T) <= 8 && sizeof(T) > alignof(T) ? sizeof(T) : alignof(T);
  static constexpr bool is_always_lock_free = __atomic_always_lock_free(sizeof(T), nullptr);
  explicit atomic_ref(T& v) noexcept : p_(&v) {}
  atomic_ref(const atomic_ref&) noexcept = default;
  atomic_ref& operator=(const atomic_ref&) = delete;

  value_type load(memory_order o = memory_order_seq_cst) const noexcept {
    value_type v;
    __atomic_load(p_, &v, static_cast<int>(o));
    return v;
  }
  operator value_type() const noexcept { return load(); }
  void store(value_type v, memory_order o = memory_order_seq_cst) const noexcept {
    __atomic_store(p_, &v, static_cast<int>(o));
  }
  value_type operator=(value_type v) const noexcept {
    store(v);
    return v;
  }
  value_type exchange(value_type v, memory_order o = memory_order_seq_cst) const noexcept {
    value_type r;
    __atomic_exchange(p_, &v, &r, static_cast<int>(o));
    return r;
  }
  bool compare_exchange_strong(value_type& e, value_type d, memory_order s, memory_order f) const noexcept {
    return __atomic_compare_exchange(p_, &e, &d, false, static_cast<int>(s), static_cast<int>(f));
  }
  bool compare_exchange_weak(value_type& e, value_type d, memory_order s, memory_order f) const noexcept {
    return __atomic_compare_exchange(p_, &e, &d, true, static_cast<int>(s), static_cast<int>(f));
  }
  bool compare_exchange_strong(value_type& e, value_type d, memory_order o = memory_order_seq_cst) const noexcept {
    return compare_exchange_strong(e, d, o, failure(o));
  }
  bool compare_exchange_weak(value_type& e, value_type d, memory_order o = memory_order_seq_cst) const noexcept {
    return compare_exchange_weak(e, d, o, failure(o));
  }
  value_type fetch_add(value_type v, memory_order o = memory_order_seq_cst) const noexcept {
    return __atomic_fetch_add(p_, v, static_cast<int>(o));
  }
  value_type fetch_sub(value_type v, memory_order o = memory_order_seq_cst) const noexcept {
    return __atomic_fetch_sub(p_, v, static_cast<int>(o));
  }
  value_type fetch_or(value_type v, memory_order o = memory_order_seq_cst) const noexcept {
    return __atomic_fetch_or(p_, v, static_cast<int>(o));
  }
  value_type fetch_and(value_type v, memory_order o = memory_order_seq_cst) const noexcept {
    return __atomic_fetch_and(p_, v, static_cast<int>(o));
  }

 private:
  static constexpr memory_order failure(memory_order o) noexcept {
    return o == memory_order_acq_rel ? memory_order_acquire : o == memory_order_release ? memory_order_relaxed : o;
  }
  T* p_;
};
}  // namespace std
#endif
#endif
