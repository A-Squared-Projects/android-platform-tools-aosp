/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <memory>
#include <new>
#include <utility>

namespace android::base {

//
// A wrapper that makes it easy to create an object of type T with static
// storage duration that never invokes the destructor in order to satisfy
// the styleguide ban on global constructors and destructors.
//
// NOTE: if you're fine with a compiler-specific solution, use [[clang::no_destroy]].
// It doesn't work in any other compiler as of 2026, so beware if you end up using that.
//
// Runtime constant example:
// const std::string& GetLineSeparator() {
//  // Forwards to std::string(size_t, char, const Allocator&) constructor.
//   static const base::NoDestructor<std::string> s(5, '-');
//   return *s;
// }
//
// More complex initialization with a lambda:
// const std::string& GetSessionNonce() {
//   static const base::NoDestructor<std::string> nonce([] {
//     std::string s(16);
//     crypto::RandString(s.data(), s.size());
//     return s;
//   }());
//   return *nonce;
// }
//
// NoDestructor<T> stores the object inline, so it also avoids a pointer
// indirection and a malloc. Also note that since C++11 static local variable
// initialization is thread-safe and so is this pattern. Code should prefer to
// use NoDestructor<T> over a function scoped static T* or T& that is dynamically
// initialized.
//
// Note that since the destructor is never run, this *will* leak memory if used
// as a stack or member variable. Furthermore, a NoDestructor<T> should only
// have global scope if it's declared with |constinit|, otherwise it would may require
// a static initializer.
//
template <typename T>
class NoDestructor final {
 public:
  // This is constexpr to allow |constinit| declarations.
  template <typename... Args>
  explicit constexpr NoDestructor(Args&&... args) noexcept
      : storage_(std::forward<Args>(args)...) {}

  // Allows copy and move construction of the contained type, to allow
  // construction from an initializer list, e.g. for std::vector.
  explicit constexpr NoDestructor(const T& x) noexcept : storage_(x) {}
  explicit constexpr NoDestructor(T&& x) noexcept : storage_(std::move(x)) {}

  NoDestructor(const NoDestructor&) = delete;
  NoDestructor& operator=(const NoDestructor&) = delete;

  constexpr ~NoDestructor() noexcept = default;

  constexpr const T& operator*() const noexcept { return *get(); }
  constexpr T& operator*() noexcept { return *get(); }

  constexpr const T* operator->() const noexcept { return get(); }
  constexpr T* operator->() noexcept { return get(); }

  constexpr const T* get() const noexcept { return &storage_.t; }
  constexpr T* get() noexcept { return &storage_.t; }

 private:
  // Use a union trick to allow constexpr initialization and still not run the destructor for the
  // active member - any other implementation requires at least C++26 for placement new and casts;
  // union, on the other hand, can declare a T member directly.
  union Storage {
    T t;

    // Union constructor has to initialize a member, and initializing a member forces the compiler
    // to check if its destructor is available as it's 'potentially called'. I think they forgot
    // specifically about this use case...
    char dummy;

    template <class... Args>
    explicit constexpr Storage(Args&&... args) noexcept : dummy() {
      if constexpr (requires { std::construct_at(&t, std::forward<Args>(args)...); }) {
        std::construct_at(&t, std::forward<Args>(args)...);
      } else {
        // It's a class that we can't construct in the standard way, no constinit for them.
        ::new (static_cast<void*>(&t)) T(std::forward<Args>(args)...);
      }
    }
    constexpr ~Storage() noexcept {}
  } storage_;
};

}  // namespace android::base
