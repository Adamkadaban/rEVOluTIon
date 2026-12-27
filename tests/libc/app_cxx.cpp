// C++ library on the target. api/libcxx/support.cpp replaces parts of libstdc++, so
// compare those with simple models over many random steps.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

extern "C" void log_line(const char *s);
int check_cxx();

#define NEED(e) do { if (!(e)) { log_line("BAD C++ " #e); return 0; } } while (0)

// Black nodes on every path, or -1 if a rule of red-black trees is broken.
static int black_height(const std::_Rb_tree_node_base *n)
{
    if (!n) return 1;
    for (auto child : { n->_M_left, n->_M_right })
        if (child && (child->_M_parent != n || (n->_M_color == std::_S_red && child->_M_color == std::_S_red))) return -1;
    int left = black_height(n->_M_left), right = black_height(n->_M_right);
    return left < 0 || left != right ? -1 : left + (n->_M_color == std::_S_black);
}

template <class Set> static bool tree_is_valid(const Set &s)
{
    auto header = s.end()._M_node;
    auto root = header->_M_parent;
    if (!root) return s.empty();
    return root->_M_color == std::_S_black && root->_M_parent == header && black_height(root) > 0 &&
           header->_M_left == std::_Rb_tree_node_base::_S_minimum(root) &&
           header->_M_right == std::_Rb_tree_node_base::_S_maximum(root);
}

struct Counted {
    static int alive;
    int v;
    Counted(int n = 0) : v(n) { alive++; }
    Counted(const Counted &o) : v(o.v) { alive++; }
    Counted &operator=(const Counted &) = default;
    ~Counted() { alive--; }
    bool operator<(const Counted &o) const { return v < o.v; }
};
int Counted::alive;

int check_cxx()
{
    std::minstd_rand random(7);
    {
        std::set<Counted> tree;
        std::unordered_map<int, int> table;
        std::array<bool, 200> model{};
        for (int step = 0; step < 6000; step++) {
            int k = random() % 200;
            bool grow = random() % 100 < (step / 1000 % 2 ? 35u : 65u);
            if (grow) {
                NEED(tree.insert(k).second == !model[k]);
                table[k] = -k;
            } else {
                NEED(tree.erase(k) == model[k] && table.erase(k) == model[k]);
            }
            model[k] = grow;
            if (step % 7) continue;
            NEED(tree_is_valid(tree));
            size_t count = std::count(model.begin(), model.end(), true);
            NEED(tree.size() == count && table.size() == count);
            auto it = tree.begin();
            for (int i = 0; i < 200; i++) if (model[i]) { NEED(it->v == i && table.at(i) == -i); ++it; }
            NEED(it == tree.end());
            for (int i = 200; i-- > 0;) if (model[i]) { --it; NEED(it->v == i); }
            NEED(it == tree.begin());
        }
        auto copy = tree;
        NEED(tree_is_valid(copy) && copy.size() == tree.size());
    }
    NEED(Counted::alive == 0);

    std::vector<int> v(300);
    std::iota(v.begin(), v.end(), 0);
    std::shuffle(v.begin(), v.end(), random);
    NEED(!std::is_sorted(v.begin(), v.end()));
    std::list<int> l(v.begin(), v.end());
    std::stable_sort(v.begin(), v.end(), std::greater<>());
    l.sort();
    l.reverse();
    NEED(std::equal(v.begin(), v.end(), l.begin(), l.end()));
    std::list<int> a{ 1, 2, 3 }, b, c{ 9 };
    a.swap(b); NEED(a.empty() && b.size() == 3);
    b.swap(c); NEED(b.front() == 9 && c.back() == 3);
    c.splice(std::next(c.begin()), b); NEED(b.empty() && c == (std::list<int>{ 1, 9, 2, 3 }));
    c.remove(2); NEED(c.size() == 3 && *std::prev(c.end()) == 3);

    std::string s = "calculator";
    for (int i = 0; i < 50; i++) s += std::to_string(i);
    NEED(s.size() == 10 + 10 + 80 && s.find("4849") == s.size() - 4 && s.substr(3, 4) == "cula");
    NEED(std::stoi("-42") == -42 && std::stod("2.5e1") == 25 && std::to_string(1.5) == "1.500000");
    std::map<std::string, std::vector<int>> words;
    for (std::string_view w : { "one", "two", "one", "three", "a word that needs memory of its own" })
        words[std::string(w)].push_back((int)w.size());
    NEED(words.size() == 4 && words["one"].size() == 2 && words.begin()->first[0] == 'a');
    std::unordered_set<std::string> seen(s.size());
    for (int i = 0; i < 300; i++) seen.insert(std::to_string(i % 100));
    NEED(seen.size() == 100 && seen.count("99") && !seen.count("100"));

    std::deque<int> d;
    for (int i = 0; i < 1000; i++) { d.push_back(i); d.push_front(-i); if (i % 3 == 0) d.pop_back(); }
    NEED(d.front() == -999 && d.size() == 2000 - 334);
    std::priority_queue<int> heap(v.begin(), v.end());
    heap.pop(); NEED(heap.top() == 298);

    std::weak_ptr<int> weak;
    {
        auto shared = std::make_shared<int>(5);
        weak = shared;
        std::function<int(int)> add = [shared](int x) { return x + *shared; };
        shared.reset();
        NEED(add(2) == 7 && !weak.expired());
    }
    NEED(weak.expired());
    std::variant<int, std::string> either = std::string("text");
    NEED(std::get<std::string>(either) == "text" && !std::get_if<int>(&either));
    std::optional<double> maybe;
    NEED(!maybe && maybe.value_or(2) == 2 && std::hypot(3.0, 4.0) == 5 && std::abs(-2.5) == 2.5);
    char text[12];
    auto end = std::to_chars(text, text + sizeof text, 255, 16).ptr;
    int value = 0;
    NEED(std::string_view(text, end - text) == "ff" && std::from_chars(text, end, value, 16).ptr == end && value == 255);
    return 1;
}
