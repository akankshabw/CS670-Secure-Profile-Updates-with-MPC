#include <bits/stdc++.h>
using namespace std;

const uint64_t MOD = 2147483647;

inline uint32_t add_mod(uint32_t a, uint32_t b) {
    long long res = (long long)a + b;
    if (res >= MOD) res -= MOD;
    return (uint32_t)res;
}


unordered_map<string,string> load_env_file(const string &filename) {
    ifstream f(filename);
    unordered_map<string,string> env;
    string line;
    while (getline(f, line)) {
        if (line.empty() || line[0] == '#') continue; 
        size_t eq = line.find('=');
        if (eq == string::npos) continue;
        string key = line.substr(0, eq);
        string val = line.substr(eq+1);
        env[key] = val;
    }
    return env;
}

inline uint32_t sub_mod(uint32_t a, uint32_t b) {
    long long res = (long long)a - b;
    if (res < 0) res += MOD;
    return (uint32_t)res;
}

inline uint32_t mul_mod(uint32_t a, uint32_t b) {
    long long res = (long long)a * b;
    res %= MOD;
    return (uint32_t)res;
}
struct Update {
    size_t row;
    vector<uint32_t> vals;
};

// Dot product of two vectors
inline uint32_t dot(const vector<uint32_t>& a, const vector<uint32_t>& b) {
    uint32_t sum = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        sum = add_mod(sum, mul_mod(a[i] , b[i]));
    }
    return sum;
}


// Reads initial matrix and updates from a share file
pair<vector<vector<uint32_t>>, vector<Update>> read_matrix_with_updates(
    const string &filename, size_t m, size_t k) {
    ifstream fin(filename);
    if (!fin) {
        cerr << "Error opening file " << filename << endl;
        exit(1);
    }
    vector<vector<uint32_t>> mat(m, vector<uint32_t>(k));
    string line;
    for (size_t i = 0; i < m; i++) {
        for (size_t j = 0; j < k; j++) {
            fin >> mat[i][j];
        }
    }

    // Skip possible blank line
    fin.ignore(numeric_limits<streamsize>::max(), '\n');

    vector<Update> updates;
    while (getline(fin, line)) {
        if (line.empty()) continue;
        stringstream ss(line);
        size_t idx;
        ss >> idx;
        vector<uint32_t> row;
        uint32_t val;
        while (ss >> val) row.push_back(val);
        updates.push_back({idx, row});
    }
    return {mat, updates};
}

// Reconstruct matrix and updates from two share files
pair<vector<vector<uint32_t>>, vector<Update>> reconstruct(const string &file0, const string &file1, size_t m, size_t k) {
    auto [mat0, upd0] = read_matrix_with_updates(file0, m, k);
    auto [mat1, upd1] = read_matrix_with_updates(file1, m, k);

    vector<vector<uint32_t>> mat(m, vector<uint32_t>(k));
    for (size_t i = 0; i < m; i++)
        for (size_t j = 0; j < k; j++)
            mat[i][j] = add_mod(mat0[i][j] , mat1[i][j]);

    vector<Update> updates;
    for (size_t qi = 0; qi < upd0.size(); qi++) {
        vector<uint32_t> row(k);
        for (size_t j = 0; j < k; j++) {
            row[j] = add_mod(upd0[qi].vals[j],  upd1[qi].vals[j]);
        }
        updates.push_back({upd0[qi].row, row});
    }
    return {mat, updates};
}

// Reads j-shares and reconstructs basis vectors
vector<size_t> reconstruct_js(const string &f0, const string &f1, size_t q, size_t n) {
    ifstream fin0(f0), fin1(f1);
    if (!fin0 || !fin1) {
        cerr << "Error opening jshare files\n";
        exit(1);
    }
    //cout<<"opened jshare files"<<endl;
    vector<size_t> js(q);
    for (size_t t = 0; t < q; t++) {
        vector<uint64_t> row(n);
        for (size_t i = 0; i < n; i++) {
            uint32_t a, b;
            fin0 >> a;
            fin1 >> b;
            row[i] = add_mod(a , b);
        }
        size_t j = max_element(row.begin(), row.end()) - row.begin();
        js[t] = j;
    }
    return js;
}

int main() {
    auto env = load_env_file(".env");

    int n = stoi(env["N"]);
    int m = stoi(env["M"]);
    int k = stoi(env["K"]);
    int q = stoi(env["Q"]);
    string queries_file = "output/queries.txt";

    // Reconstruct U and V
    auto [U, Uupdates] = reconstruct("output/U_shares0.txt", "output/U_shares1.txt", m, k);
    auto [V, Vupdates] = reconstruct("output/V_shares0.txt", "output/V_shares1.txt", n, k);

    // Read queries (i indices only for now)
    vector<size_t> queries;
    {
        ifstream fq(queries_file);
        size_t idx;
        int i=0;
        while (i<q){
            fq >> idx;
            queries.push_back(idx);
            i++;
        }
    }

    // Reconstruct j indices
    vector<size_t> js = reconstruct_js("output/party0.jshares", "output/party1.jshares", q, n);
    // Simulate updates
    for (size_t qi = 0; qi < q && qi < Uupdates.size(); qi++) {
        size_t i = queries[qi];
        size_t j = js[qi];

        vector<uint32_t> ui = U[i];
        vector<uint32_t> vj = V[j]; 
        uint32_t inner = dot(ui, vj); 
        uint32_t delta = sub_mod(1 , inner); 
        vector<uint32_t> ui_new(k);
        for (size_t t = 0; t < k; t++) {
            ui_new[t] = add_mod(ui[t],  mul_mod(vj[t] , delta)); 
        }

        bool ok = (ui_new == Uupdates[qi].vals);
        cout << "Query " << qi << ", row " << i << ": "
             << (ok ? "Correct" : "Mismatch") << endl;
        if (!ok) {
            cout << "Expected (log): " << ui_new[0] << " ..." << endl;
            cout << "Computed:       " << Uupdates[qi].vals[0] << " ..." << endl;
        }

        U[i] = ui_new; 
    }
    cout<<"All queries processed."<<endl;
    return 0;
}
