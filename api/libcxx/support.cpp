// What the compiler's C++ headers expect from libstdc++, which is not built for code
// that runs in place. api/project.py adds this file to programs with C++ sources.
#include <list>
#include <map>
#include <memory>
#include <cstdarg>
#include <cstdio>
#include <new>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include "../libc/internal.h"

namespace std {

const nothrow_t nothrow{};

template class allocator<char>;
template class allocator<wchar_t>;
template class basic_string<char>;
template class basic_string<wchar_t>;

bool _Sp_make_shared_tag::_S_eq(const type_info &) noexcept { return false; }

// Exceptions are off, so an error that would throw ends the program with its message.
#define FAILS(name) void name(const char *what) { __evo_fatal(what); }
FAILS(__throw_logic_error) FAILS(__throw_domain_error) FAILS(__throw_invalid_argument)
FAILS(__throw_length_error) FAILS(__throw_out_of_range) FAILS(__throw_runtime_error)
FAILS(__throw_range_error) FAILS(__throw_overflow_error) FAILS(__throw_underflow_error)
void __throw_bad_alloc() { __evo_fatal("Out of memory"); }
void __throw_bad_array_new_length() { __evo_fatal("Out of memory"); }
void __throw_bad_exception() { __evo_fatal("std::bad_exception"); }
void __throw_bad_cast() { __evo_fatal("std::bad_cast"); }
void __throw_bad_function_call() { __evo_fatal("std::bad_function_call"); }
void __throw_out_of_range_fmt(const char *format, ...)
{
    char text[100];
    va_list ap;
    va_start(ap, format);
    vsnprintf(text, sizeof text, format, ap);
    va_end(ap);
    __evo_fatal(text);
}
void terminate() noexcept { __evo_fatal("std::terminate"); }
#ifdef _GLIBCXX_VERBOSE_ASSERT
void __glibcxx_assert_fail(const char *, int, const char *, const char *condition) noexcept
{
    __evo_fatal(condition ? condition : "C++ library assertion");
}
#endif

// Lists
namespace __detail {
void _List_node_base::_M_hook(_List_node_base *const position) noexcept
{
    _M_next = position;
    _M_prev = position->_M_prev;
    position->_M_prev->_M_next = this;
    position->_M_prev = this;
}
void _List_node_base::_M_unhook() noexcept
{
    _M_prev->_M_next = _M_next;
    _M_next->_M_prev = _M_prev;
}
void _List_node_base::_M_reverse() noexcept
{
    _List_node_base *node = this;
    do {
        _List_node_base *next = node->_M_next;
        node->_M_next = node->_M_prev;
        node->_M_prev = next;
        node = next;
    } while (node != this);
}
void _List_node_base::_M_transfer(_List_node_base *const first, _List_node_base *const last) noexcept
{
    if (this == last) return;
    _List_node_base *tail = last->_M_prev;
    first->_M_prev->_M_next = last;
    last->_M_prev = first->_M_prev;
    first->_M_prev = _M_prev;
    tail->_M_next = this;
    _M_prev->_M_next = first;
    _M_prev = tail;
}
void _List_node_base::swap(_List_node_base &a, _List_node_base &b) noexcept
{
    _List_node_base marker;
    auto move = [](_List_node_base &from, _List_node_base &to) {
        to._M_next = to._M_prev = &to;
        if (from._M_next != &from) to._M_transfer(from._M_next, &from);
        from._M_next = from._M_prev = &from;
    };
    move(a, marker);
    move(b, a);
    move(marker, b);
}
}

// Red-black trees, for map and set. The header is the parent of the root, and its
// children are the first and last node.
using Node = _Rb_tree_node_base;

static bool is_black(const Node *n) { return !n || n->_M_color == _S_black; }

Node *_Rb_tree_increment(Node *n) throw()
{
    if (n->_M_right) return Node::_S_minimum(n->_M_right);
    Node *up = n->_M_parent;
    while (n == up->_M_right) { n = up; up = up->_M_parent; }
    return n->_M_right != up ? up : n;
}
Node *_Rb_tree_decrement(Node *n) throw()
{
    if (n->_M_color == _S_red && n->_M_parent->_M_parent == n) return n->_M_right;  // the header
    if (n->_M_left) return Node::_S_maximum(n->_M_left);
    Node *up = n->_M_parent;
    while (n == up->_M_left) { n = up; up = up->_M_parent; }
    return up;
}
const Node *_Rb_tree_increment(const Node *n) throw() { return _Rb_tree_increment(const_cast<Node *>(n)); }
const Node *_Rb_tree_decrement(const Node *n) throw() { return _Rb_tree_decrement(const_cast<Node *>(n)); }

// Put `to` where `from` is.
static void replace(Node *from, Node *to, Node &header)
{
    if (header._M_parent == from) header._M_parent = to;
    else if (from->_M_parent->_M_left == from) from->_M_parent->_M_left = to;
    else from->_M_parent->_M_right = to;
    if (to) to->_M_parent = from->_M_parent;
}
static void rotate(Node *n, bool left, Node &header)
{
    Node *up = left ? n->_M_right : n->_M_left, *&inner = left ? up->_M_left : up->_M_right;
    (left ? n->_M_right : n->_M_left) = inner;
    if (inner) inner->_M_parent = n;
    replace(n, up, header);
    inner = n;
    n->_M_parent = up;
}

void _Rb_tree_insert_and_rebalance(const bool left, Node *n, Node *parent, Node &header) throw()
{
    n->_M_parent = parent;
    n->_M_left = n->_M_right = nullptr;
    n->_M_color = _S_red;
    if (left) {
        parent->_M_left = n;                    // for an empty tree this is the first node
        if (parent == &header) header._M_parent = header._M_right = n;
        else if (parent == header._M_left) header._M_left = n;
    } else {
        parent->_M_right = n;
        if (parent == header._M_right) header._M_right = n;
    }
    while (n != header._M_parent && n->_M_parent->_M_color == _S_red) {
        Node *up = n->_M_parent, *top = up->_M_parent;
        bool side = up == top->_M_left;
        Node *uncle = side ? top->_M_right : top->_M_left;
        top->_M_color = _S_red;
        if (!is_black(uncle)) {
            up->_M_color = uncle->_M_color = _S_black;
            n = top;
            continue;
        }
        if (n == (side ? up->_M_right : up->_M_left)) {
            rotate(up, side, header);
            up = n;
        }
        up->_M_color = _S_black;
        rotate(top, !side, header);
        break;
    }
    header._M_parent->_M_color = _S_black;
}

Node *_Rb_tree_rebalance_for_erase(Node *const n, Node &header) throw()
{
    if (header._M_left == n) header._M_left = n->_M_right ? Node::_S_minimum(n->_M_right) : n->_M_parent;
    if (header._M_right == n) header._M_right = n->_M_left ? Node::_S_maximum(n->_M_left) : n->_M_parent;
    Node *child, *up;                           // what moves up, and its new parent
    bool black = n->_M_color == _S_black;       // whether a black node is lost
    if (n->_M_left && n->_M_right) {
        Node *next = Node::_S_minimum(n->_M_right);
        black = next->_M_color == _S_black;
        child = next->_M_right;
        up = next->_M_parent == n ? next : next->_M_parent;
        if (up != next) {
            replace(next, child, header);
            next->_M_right = n->_M_right;
            next->_M_right->_M_parent = next;
        }
        replace(n, next, header);
        next->_M_left = n->_M_left;
        next->_M_left->_M_parent = next;
        next->_M_color = n->_M_color;
    } else {
        child = n->_M_left ? n->_M_left : n->_M_right;
        up = n->_M_parent;
        replace(n, child, header);
    }
    if (!black) return n;
    while (child != header._M_parent && is_black(child)) {
        bool left = child == up->_M_left;
        Node *other = left ? up->_M_right : up->_M_left;
        if (other->_M_color == _S_red) {
            other->_M_color = _S_black;
            up->_M_color = _S_red;
            rotate(up, left, header);
            other = left ? up->_M_right : up->_M_left;
        }
        Node *&near = left ? other->_M_left : other->_M_right, *&far = left ? other->_M_right : other->_M_left;
        if (is_black(near) && is_black(far)) {
            other->_M_color = _S_red;
            child = up;
            up = up->_M_parent;
            continue;
        }
        if (is_black(far)) {
            near->_M_color = _S_black;
            other->_M_color = _S_red;
            rotate(other, !left, header);
            other = left ? up->_M_right : up->_M_left;
        }
        other->_M_color = up->_M_color;
        up->_M_color = _S_black;
        (left ? other->_M_right : other->_M_left)->_M_color = _S_black;
        rotate(up, left, header);
        break;
    }
    if (child) child->_M_color = _S_black;
    return n;
}

// Hash tables
size_t _Hash_bytes(const void *data, size_t length, size_t seed)
{
    auto p = static_cast<const unsigned char *>(data);
    size_t h = seed ^ 2166136261u;
    while (length--) h = (h ^ *p++) * 16777619u;
    return h ^ h >> 15;
}
size_t _Fnv_hash_bytes(const void *data, size_t length, size_t seed) { return _Hash_bytes(data, length, seed); }

namespace __detail {
size_t _Prime_rehash_policy::_M_next_bkt(size_t n) const
{
    static const unsigned char small[] = { 1, 2, 2, 3, 5, 5, 7, 7, 11, 11, 11, 11, 13, 13 };
    if (n < sizeof small) {
        n = small[n];
    } else {
        for (n |= 1;; n += 2) {
            size_t d = 3;
            while (d * d <= n && n % d) d += 2;
            if (d * d > n) break;
        }
    }
    _M_next_resize = static_cast<size_t>(n * static_cast<double>(_M_max_load_factor));
    return n;
}
pair<bool, size_t> _Prime_rehash_policy::_M_need_rehash(size_t buckets, size_t count, size_t added) const
{
    if (count + added <= _M_next_resize) return { false, 0 };
    size_t start = _M_next_resize ? 0 : 11, wanted = count + added > start ? count + added : start;
    double least = wanted / static_cast<double>(_M_max_load_factor);
    if (least >= buckets) {
        size_t next = static_cast<size_t>(least) + 1;
        return { true, _M_next_bkt(next > buckets * 2 ? next : buckets * 2) };
    }
    _M_next_resize = static_cast<size_t>(buckets * static_cast<double>(_M_max_load_factor));
    return { false, 0 };
}
}

}
