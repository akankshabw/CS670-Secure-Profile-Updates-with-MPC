#include <fstream>
#include <iostream>
#include <random>
#include "common.hpp"
#include <boost/asio.hpp>
using namespace std;
int main(int argc, char** argv) {
    if (argc < 5) {
        cerr << "usage: gen_queries m n k q\n";
        return 1;
    }

    size_t m = stoull(argv[1]); // number of users
    size_t n = stoull(argv[2]); // number of items
    size_t k = stoull(argv[3]); // number of features
    size_t q = stoull(argv[4]); // number of queries

    mt19937 rng(12345);  // fixed seed for reproducibility

    // Output files
    ofstream fq("output/queries.txt");          // public i
    ofstream f0j("output/party0.jshares");      // P0's share of j
    ofstream f1j("output/party1.jshares");      // P1's share of j

    // Public user index i
    for (size_t t = 0; t < q; ++t) {
        size_t i = rng() % m;
        fq << i <<" ";
    }
    fq << "\n";

    // Create one-hot basis vector e_j for secret item index j and share it between two parties
    for (size_t t = 0; t < q; ++t) {
        int j = rng() % n;
        fq<< j << "\n";

        vector<uint32_t> basis(n, 0);
        basis[j] = 1;

        vector<uint32_t> ej0(n), ej1(n);
        for (size_t idx = 0; idx < n; ++idx) {
            ej0[idx] = rng()%MOD;
            ej1[idx] = sub_mod(basis[idx] , ej0[idx]) ;
        }

        for (size_t idx = 0; idx < n; ++idx) f0j << ej0[idx] << " ";
        f0j << "\n";
        
        for (size_t idx = 0; idx < n; ++idx) f1j << ej1[idx] << " ";
        f1j << "\n";
    }
    cout << "Generated:\n";
    cout << " - Public queries (i) to queries.txt\n";
    cout << " - Secret shares of item index j to party0.jshares and party1.jshares\n";
    return 0;   
}
