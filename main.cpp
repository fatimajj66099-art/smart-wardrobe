// main.cpp : Smart Wardrobe & Outfit Planner
// Build: g++ -std=c++17 main.cpp -o wardrobe
#include "wardrobe.h"
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
using namespace std;

const string SAVE = "wardrobe.txt";

static string lower(string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static vector<string> split(const string& s, char d) {
    vector<string> v; string t; stringstream in(s);
    while (getline(in, t, d)) v.push_back(t);
    return v;
}
static string readLine(const string& prompt) {
    cout << prompt;
    string s;
    if (!getline(cin, s)) exit(0);
    replace(s.begin(), s.end(), '|', '/');       // '|' is the file separator
    return s;
}
static int readInt(const string& prompt, int lo, int hi) {
    while (true) {
        stringstream in(readLine(prompt));
        int v;
        if (in >> v && v >= lo && v <= hi) return v;
        cout << "Enter a number from " << lo << " to " << hi << ".\n";
    }
}

// HSL colour harmony: {score %, type}
static pair<int, string> harmony(const vector<ClothingItem>& a) {
    if (a.size() < 2) return {0, "Pick two or more"};
    vector<double> hues;
    for (auto& x : a) {
        double c[3];
        for (int i = 0; i < 3; i++) c[i] = stoi(x.hex.substr(1 + 2 * i, 2), nullptr, 16) / 255.0;
        double M = max({c[0], c[1], c[2]}), m = min({c[0], c[1], c[2]}), d = M - m, l = (M + m) / 2;
        double s = d == 0 ? 0 : d / (1 - fabs(2 * l - 1));
        if (s <= 0.18 || l <= 0.15 || l >= 0.9) continue;            // neutral colour
        double h = M == c[0] ? fmod((c[1] - c[2]) / d + 6, 6.0)
                 : M == c[1] ? (c[2] - c[0]) / d + 2 : (c[0] - c[1]) / d + 4;
        hues.push_back(h * 60);
    }
    if (hues.empty()) return {88, "Monochromatic (neutrals)"};
    if (hues.size() == 1) return {90, "Monochromatic with neutrals"};
    double mx = 0; bool triad = true;
    for (size_t i = 0; i < hues.size(); i++)
        for (size_t j = i + 1; j < hues.size(); j++) {
            double d = fabs(hues[i] - hues[j]);
            d = min(d, 360 - d);
            mx = max(mx, d);
            if (!(d < 30 || (d > 95 && d < 145))) triad = false;
        }
    if (mx <= 15) return {94, "Monochromatic"};
    if (mx <= 50) return {88, "Analogous"};
    if (triad && mx > 95) return {82, "Triadic"};
    if (mx >= 145) return {91, "Complementary"};
    return {48, "Clashing"};
}

struct Outfit { double score; vector<int> ids; };

class WardrobeManager {
    unordered_map<int, ClothingItem> items;      // O(1) average lookup
    CategoryTree tree;
    WardrobeBST bst;
    WardrobeAVL avl;
    OutfitGraph graph;
    LaundryQueue laundry;
    HistoryStack history;
    int slot[5] = {0, 0, 0, 0, 0};               // 0 = empty
    int nextId = 1, weather = 0, occasion = 0;
    vector<Outfit> ranked;                       // order popped from the max-heap
    size_t cursor = 0;

    vector<int> ids() const {
        vector<int> v;
        for (auto& p : items) v.push_back(p.first);
        sort(v.begin(), v.end());
        return v;
    }
    void show(int id) const {
        const ClothingItem& x = items.at(id);
        cout << '#' << x.id << "  " << x.name << " | " << CATS[x.cat] << '/' << x.sub << " | " << x.hex
             << " | warmth " << x.warmth << " | " << x.grams << " g | " << x.tags << " | worn " << x.wear
             << " | " << (laundry.has(id) ? "In Laundry" : "Clean") << '\n';
    }
    void index(const ClothingItem& x) {
        bst.insert({lower(x.name), x.id});
        avl.insert({x.warmth, x.id});
    }
    int pairScore(const ClothingItem& a, const ClothingItem& b) const {
        int w = harmony({a, b}).first;
        for (char t : a.tags) if (b.tags.find(t) != string::npos) w += 5;
        return w;
    }
    void refresh() {                             // category tree + graph
        tree.clear(); graph.clear(); ranked.clear();
        vector<int> v = ids();
        for (size_t i = 0; i < v.size(); i++) {
            tree.add(items[v[i]]);
            for (size_t j = i + 1; j < v.size(); j++)
                if (items[v[i]].cat != items[v[j]].cat)
                    graph.addEdge(v[i], v[j], pairScore(items[v[i]], items[v[j]]));
        }
    }

    // ---------- persistence and history ----------
    string serialize() const {
        ostringstream o;
        o << "N|" << nextId << '\n';
        for (int id : ids()) {
            const ClothingItem& x = items.at(id);
            o << "I|" << id << '|' << x.name << '|' << x.cat << '|' << x.sub << '|' << x.hex << '|'
              << x.warmth << '|' << x.grams << '|' << x.tags << '|' << x.wear << '\n';
        }
        for (auto& e : laundry.q) o << "Q|" << e.first << '|' << e.second << '\n';
        for (int c = 0; c < 5; c++) o << "S|" << c << '|' << slot[c] << '\n';
        return o.str();
    }
    void restore(const string& data) {
        items.clear(); laundry.q.clear(); bst.clear(); avl.clear();
        for (auto& line : split(data, '\n')) {
            auto f = split(line, '|');
            if (f.empty()) continue;
            if (f[0] == "N") nextId = stoi(f.at(1));
            else if (f[0] == "I") {
                ClothingItem x{stoi(f.at(1)), f.at(2), stoi(f.at(3)), f.at(4), f.at(5),
                               stoi(f.at(6)), stoi(f.at(7)), f.at(8), stoi(f.at(9))};
                items[x.id] = x;
                index(x);
            }
            else if (f[0] == "Q") laundry.enqueue(stoi(f.at(1)), stoi(f.at(2)));
            else if (f[0] == "S") slot[stoi(f.at(1))] = stoi(f.at(2));
        }
        refresh();
    }
    void save() const { ofstream(SAVE) << serialize(); }
    void record() { history.record(serialize()); }

    void seed() {
        const char* data =
            "Camel Trench,0,Coat,#b98b5e,4,FC,1100;Navy Blazer,0,Blazer,#24344f,3,FP,700;"
            "Black Puffer,0,Jacket,#17181b,5,C,900;Olive Rain Shell,0,Jacket,#6b7044,2,CS,420;"
            "White Oxford,1,Shirt,#f3f2ee,2,FCP,250;Charcoal Knit,1,Sweater,#3d4046,4,CF,450;"
            "Rust Tee,1,Tee,#a8512f,1,C,180;Sky Sport Tee,1,Tee,#6fa8d6,1,S,140;"
            "Indigo Jeans,2,Jeans,#2f4570,3,CP,650;Black Trousers,2,Trousers,#1b1c20,3,FPC,480;"
            "Stone Chinos,2,Chinos,#c8bba2,2,CF,420;Training Shorts,2,Shorts,#303236,1,SC,160;"
            "White Sneakers,3,Sneakers,#f5f5f2,2,CS,720;Oxblood Loafers,3,Loafers,#5a1f24,2,FPC,780;"
            "Black Boots,3,Boots,#141416,4,CPF,1100;Running Shoes,3,Sneakers,#2e8b83,1,S,560;"
            "Mustard Scarf,4,Scarf,#c9962c,4,C,150;Silver Watch,4,Watch,#b9bdc3,1,FPC,120";
        for (auto& row : split(data, ';')) {
            auto f = split(row, ',');
            ClothingItem x{nextId++, f[0], stoi(f[1]), f[2], f[3], stoi(f[4]), stoi(f[6]), f[5], 0};
            items[x.id] = x;
            index(x);
        }
        refresh();
        save();
    }

    // ---------- suggestions ----------
    vector<int> pool() const {                   // AVL range query + filters
        const int lo[] = {1, 1, 2, 3, 2}, hi[] = {5, 2, 3, 5, 4};
        const char tag[] = {0, 'C', 'F', 'F', 'S', 'P'};
        vector<int> out;
        for (int id : avl.range(lo[weather], hi[weather]))
            if (!laundry.has(id) && (!occasion || items.at(id).tags.find(tag[occasion]) != string::npos))
                out.push_back(id);
        return out;
    }
    vector<ClothingItem> gather(const vector<int>& v) const {
        vector<ClothingItem> out;
        for (int id : v) if (items.count(id)) out.push_back(items.at(id));
        return out;
    }
    double score(const vector<int>& v) const {
        double sum = 0; int n = 0;
        for (size_t i = 0; i < v.size(); i++)
            for (size_t j = i + 1; j < v.size(); j++) { sum += graph.weight(v[i], v[j]); n++; }
        return harmony(gather(v)).first * 0.7 + (n ? sum / n : 0) * 0.3;
    }
    void generate() {
        vector<int> by[5];
        for (int id : pool()) by[items[id].cat].push_back(id);
        Heap<Outfit> heap([](const Outfit& a, const Outfit& b) { return a.score > b.score; });
        for (int t : by[1]) for (int b : by[2]) for (int s : by[3]) {
            vector<int> o{t, b, s};
            for (int c : {0, 4}) {
                if (c == 0 && weather == 1) continue;            // no coat when hot
                int best = 0; double top = -1;
                for (int id : by[c]) {
                    o.push_back(id);
                    double v = score(o);
                    o.pop_back();
                    if (v > top) { top = v; best = id; }
                }
                if (best) o.push_back(best);
            }
            heap.push({score(o), o});
        }
        ranked.clear();
        while (!heap.empty()) ranked.push_back(heap.pop());
        cursor = 0;
    }
    void printOutfit() const {
        vector<int> v;
        for (int c = 0; c < 5; c++) {
            cout << "  " << CATS[c] << ": ";
            if (items.count(slot[c])) { cout << items.at(slot[c]).name << '\n'; v.push_back(slot[c]); }
            else cout << "-\n";
        }
        auto h = harmony(gather(v));
        cout << "  Harmony [" << string(h.first / 5, '#') << string(20 - h.first / 5, '.') << "] "
             << h.first << "% " << h.second << '\n';
    }

public:
    void load() {
        ifstream in(SAVE);
        if (!in) { seed(); return; }
        stringstream s; s << in.rdbuf();
        restore(s.str());
    }
    void list() {
        int c = readInt("Category (0 all, 1 Outerwear, 2 Tops, 3 Bottoms, 4 Shoes, 5 Accessories): ", 0, 5);
        for (int id : bst.traverse(1)) if (!c || items[id].cat == c - 1) show(id);   // A to Z
    }
    void search() {
        string s = lower(readLine("Name or ID: "));
        bool found = false;
        if (!s.empty() && s.size() < 9 && s.find_first_not_of("0123456789") == string::npos) {
            if (items.count(stoi(s))) { show(stoi(s)); found = true; }               // hash map
        } else
            for (int id : bst.traverse(1))
                if (lower(items[id].name).find(s) != string::npos) { show(id); found = true; }
        if (!found) cout << "No match.\n";
    }
    void add() {
        ClothingItem x;
        x.name = readLine("Name: ");
        x.cat = readInt("Category (1 Outerwear, 2 Tops, 3 Bottoms, 4 Shoes, 5 Accessories): ", 1, 5) - 1;
        x.sub = readLine("Sub-type: ");
        while (true) {
            x.hex = readLine("Colour as #rrggbb: ");
            if (x.hex.size() == 7 && x.hex[0] == '#' &&
                x.hex.find_first_not_of("0123456789abcdefABCDEF", 1) == string::npos) break;
        }
        x.warmth = readInt("Warmth 1-5: ", 1, 5);
        x.grams = readInt("Weight in grams: ", 1, 10000);
        x.tags = readLine("Tags (C casual, F formal, S sport, P party), e.g. CF: ");
        for (auto& c : x.tags) c = (char)toupper((unsigned char)c);
        record();
        x.id = nextId++;
        items[x.id] = x;
        avl.rotations.clear();
        index(x);
        refresh();
        save();
        cout << "Added #" << x.id << '\n';
        for (auto& r : avl.rotations) cout << "AVL rebalanced (" << r << " rotation)\n";
    }
    void erase() {
        int id = readInt("ID to delete (0 cancels): ", 0, 1000000);
        if (!items.count(id)) return;
        record();
        avl.rotations.clear();
        bst.remove({lower(items[id].name), id});
        avl.remove({items[id].warmth, id});
        items.erase(id);
        laundry.remove(id);
        for (int& s : slot) if (s == id) s = 0;
        refresh();
        save();
        cout << "Deleted. Undo restores it.\n";
        for (auto& r : avl.rotations) cout << "AVL rebalanced (" << r << " rotation)\n";
    }
    void filters() {
        weather = readInt("Weather (0 any, 1 Hot, 2 Mild, 3 Cold, 4 Rainy): ", 0, 4);
        occasion = readInt("Occasion (0 any, 1 Casual, 2 Formal, 3 Work, 4 Gym, 5 Night Out): ", 0, 5);
        ranked.clear();
    }
    void shuffle() {
        if (ranked.empty()) generate();
        else cursor = (cursor + 1) % ranked.size();
        if (ranked.empty()) { cout << "No complete outfit. Loosen filters or run a wash.\n"; return; }
        record();
        for (int& s : slot) s = 0;
        for (int id : ranked[cursor].ids) slot[items[id].cat] = id;
        save();
        cout << "Outfit " << cursor + 1 << " of " << ranked.size() << '\n';
        printOutfit();
    }
    void assign() {                              // console version of drag and drop
        int id = readInt("Item ID to place in its slot (0 cancels): ", 0, 1000000);
        if (!items.count(id) || laundry.has(id)) { cout << "Not available.\n"; return; }
        record();
        slot[items[id].cat] = id;
        save();
        printOutfit();
    }
    void smartSwap() {
        printOutfit();
        int c = readInt("Swap slot (1 Outerwear, 2 Top, 3 Bottom, 4 Shoes, 5 Accessory): ", 1, 5) - 1;
        vector<int> others;
        for (int i = 0; i < 5; i++) if (i != c && items.count(slot[i])) others.push_back(slot[i]);
        vector<int> now = others;
        if (items.count(slot[c])) now.push_back(slot[c]);
        int base = items.count(slot[c]) ? harmony(gather(now)).first : 0;
        int best = 0, top = -1;
        for (int id : pool()) {
            if (items[id].cat != c || id == slot[c]) continue;
            vector<int> trial = others;
            trial.push_back(id);
            if (!others.empty() && harmony(gather(trial)).first < base) continue;
            int w = 0;
            for (int o : others) w += graph.weight(o, id);
            if (w > top) { top = w; best = id; }
        }
        if (!best) { cout << "No alternative keeps the harmony score.\n"; return; }
        record();
        slot[c] = best;
        save();
        printOutfit();
    }
    void wear() {
        int id = readInt("Item ID worn (0 = whole current outfit): ", 0, 1000000);
        vector<int> v;
        if (id) v.push_back(id);
        else for (int s : slot) v.push_back(s);
        v.erase(remove_if(v.begin(), v.end(), [&](int i) { return !items.count(i) || laundry.has(i); }), v.end());
        if (v.empty()) { cout << "Nothing to send.\n"; return; }
        record();
        for (int i : v) {
            laundry.enqueue(i);
            items[i].wear++;
            for (int& s : slot) if (s == i) s = 0;
        }
        ranked.clear();
        save();
        cout << v.size() << " item(s) enqueued to Laundry.\n";
    }
    void wash() {
        if (laundry.q.empty()) { cout << "Queue is empty.\n"; return; }
        record();
        cout << laundry.wash() << " item(s) returned clean.\n";
        ranked.clear();
        save();
    }
    void undoRedo(bool undo) {
        string state = serialize();
        bool ok = undo ? HistoryStack::travel(history.undoStack, history.redoStack, state)
                       : HistoryStack::travel(history.redoStack, history.undoStack, state);
        if (!ok) { cout << "Nothing to " << (undo ? "undo" : "redo") << ".\n"; return; }
        restore(state);
        save();
        cout << (undo ? "Undo" : "Redo") << " successful.\n";
    }
    void pack() {
        filters();
        int days = readInt("Trip days: ", 1, 30);
        bool kg = readInt("Limit by (1 weight in kg, 2 item count): ", 1, 2) == 1;
        int limit = readInt("Maximum: ", 1, 100);
        int cap = kg ? limit * 100 : limit;      // weight unit = 10 g
        auto cost = [&](int id) { return kg ? (items[id].grams + 9) / 10 : 1; };

        Heap<pair<int, int>> light([](const pair<int, int>& a, const pair<int, int>& b) { return a < b; });
        for (int id : pool()) light.push({items[id].grams, id});   // min-heap by weight

        vector<int> base, cand;
        int count[5] = {0}, used = 0;
        while (!light.empty()) {
            int id = light.pop().second, c = items[id].cat;
            count[c]++;
            if (count[c] == 1 && c >= 1 && c <= 3) { base.push_back(id); used += cost(id); }
            else if (count[c] <= (c == 3 ? 2 : days)) cand.push_back(id);
        }
        if (used > cap) { cout << "Capacity too small for a top, bottom and shoes.\n"; return; }

        const int value[5] = {3, 7, 8, 4, 2};    // versatility per category
        vector<pair<int, vector<int>>> dp(cap - used + 1);         // 0/1 knapsack
        for (int id : cand)
            for (int w = cap - used; w >= cost(id); w--) {
                int v = dp[w - cost(id)].first + value[items[id].cat];
                if (v > dp[w].first) {
                    vector<int> set = dp[w - cost(id)].second;
                    set.push_back(id);
                    dp[w] = {v, set};
                }
            }
        for (int id : dp.back().second) base.push_back(id);

        int n[5] = {0}, grams = 0;
        for (int id : base) { n[items[id].cat]++; grams += items[id].grams; show(id); }
        long long outfits = 1LL * n[1] * n[2] * n[3] * max(n[0], 1) * (n[4] + 1);
        cout << "Total " << grams / 1000.0 << " kg, " << base.size() << " items, "
             << outfits << " unique outfits.\n";
    }
    void inspect() {
        auto names = [&](const vector<int>& v) {
            for (size_t i = 0; i < v.size(); i++) cout << (i ? " -> " : "") << items[v[i]].name;
            cout << '\n';
        };
        cout << "\n== CategoryTree (N-ary), traversal O(n) ==\n"; tree.print();
        cout << "\n== BST by name, average O(log n), worst O(n) ==\n"; bst.print();
        cout << "Pre-order: "; names(bst.traverse(0));
        cout << "In-order: "; names(bst.traverse(1));
        cout << "Post-order: "; names(bst.traverse(2));
        cout << "\n== AVL by warmth, O(log n) ==\n"; avl.print();
        cout << "\n== Hash map, O(1) average ==\n" << items.size() << " items, "
             << items.bucket_count() << " buckets\n";
        if (!items.empty()) {
            int start = ids().front();
            cout << "\n== Graph, BFS and DFS O(V+E) ==\nBFS: "; names(graph.bfs(start));
            cout << "DFS: "; names(graph.dfs(start));
        }
        cout << "\n== Laundry FIFO queue, O(1) enqueue/dequeue ==\n";
        for (auto& e : laundry.q) cout << items[e.first].name << " (" << e.second << " washes)\n";
        cout << "\n== Undo/Redo stacks ==\nundo " << history.undoStack.size()
             << ", redo " << history.redoStack.size() << '\n';
        cout << "\n== Max-heap results, pop O(log n) ==\n";
        for (size_t i = 0; i < ranked.size() && i < 5; i++) cout << i + 1 << ". score " << ranked[i].score << '\n';
        Heap<pair<int, int>> least([](const pair<int, int>& a, const pair<int, int>& b) { return a < b; });
        for (int id : ids()) least.push({items[id].wear, id});
        cout << "\n== Min-heap, 5 least-worn ==\n";
        for (int i = 0; i < 5 && !least.empty(); i++) {
            auto p = least.pop();
            cout << items[p.second].name << " (" << p.first << ")\n";
        }
    }
};

int main() {
    WardrobeManager app;
    try { app.load(); }
    catch (const exception&) { cout << SAVE << " is damaged. Rename or delete it, then run again.\n"; return 1; }
    while (true) {
        cout << "\n=== SMART WARDROBE ===\n"
                " 1 List      2 Search    3 Add       4 Delete\n"
                " 5 Filters   6 Shuffle   7 Assign    8 Smart Swap\n"
                " 9 Wear     10 Wash     11 Undo     12 Redo\n"
                "13 Packing  14 DSA Inspector          0 Exit\n";
        switch (readInt("Choice: ", 0, 14)) {
            case 1: app.list(); break;
            case 2: app.search(); break;
            case 3: app.add(); break;
            case 4: app.erase(); break;
            case 5: app.filters(); break;
            case 6: app.shuffle(); break;
            case 7: app.assign(); break;
            case 8: app.smartSwap(); break;
            case 9: app.wear(); break;
            case 10: app.wash(); break;
            case 11: app.undoRedo(true); break;
            case 12: app.undoRedo(false); break;
            case 13: app.pack(); break;
            case 14: app.inspect(); break;
            default: return 0;
        }
    }
}
