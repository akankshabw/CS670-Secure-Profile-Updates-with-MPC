#include "common.hpp"
#include <fstream>
#if !defined(ROLE_p0) && !defined(ROLE_p1)
#error "ROLE must be defined as ROLE_p0 or ROLE_p1"
#endif

// ----------------------- Setup connections -----------------------

// Setup connection to P2 (P0/P1 act as clients, P2 acts as server)
awaitable<tcp::socket> setup_server_connection(boost::asio::io_context& io_context, tcp::resolver& resolver) {
    tcp::socket sock(io_context);

    auto endpoints_p2 = resolver.resolve("p2", "9002");
    co_await boost::asio::async_connect(sock, endpoints_p2, use_awaitable);

    co_return sock;
}

// Setup peer connection between P0 and P1
awaitable<tcp::socket> setup_peer_connection(boost::asio::io_context& io_context, tcp::resolver& resolver) {
    tcp::socket sock(io_context);
#ifdef ROLE_p0
    auto endpoints_p1 = resolver.resolve("p1", "9001");
    co_await boost::asio::async_connect(sock, endpoints_p1, use_awaitable);
#else
    tcp::acceptor acceptor(io_context, tcp::endpoint(tcp::v4(), 9001));
    sock = co_await acceptor.async_accept(use_awaitable);
#endif
    co_return sock;
}


// Initialize Matrix with random values and write to file
void initialize_matrix(vector<vector<uint32_t>>& mat, mt19937& rng, ofstream& fu) {

    for (auto& row : mat) {
        for (auto& val : row) {
            val = rng()%MOD;
            fu << val << " ";
        }
        fu << "\n";
    }
    return;
}

// ----------------------- Main protocol -----------------------
awaitable<void> run(boost::asio::io_context& io_context, size_t m, size_t n, size_t k, size_t q) {
    tcp::resolver resolver(io_context);

    // Step 1: connect to P2 and receive seed for initialization of U and V matrices
    tcp::socket server_sock = co_await setup_server_connection(io_context, resolver);
    uint32_t seed;
    co_await boost::asio::async_read(server_sock, boost::asio::buffer(&seed, sizeof(seed)), use_awaitable);

    cout << (
    #ifdef ROLE_p0
            "P0"
    #else
            "P1"
    #endif
    ) << " received from P2: " << seed << endl;


    // Step 2: connect to peer (P0 <-> P1)
    tcp::socket peer_sock = co_await setup_peer_connection(io_context, resolver);


    // Step 3: shared generation of U and V
    mt19937 rng(seed);
    using Matrix = vector<vector<uint32_t>>;
    Matrix U_share(m, vector<uint32_t>(k));
    Matrix V_share(n, vector<uint32_t>(k));
    ofstream fu(
    #ifdef ROLE_p0
        "output/U_shares0.txt"
    #else 
        "output/U_shares1.txt"    
    #endif
    );     
    ofstream fv(
    #ifdef ROLE_p0
        "output/V_shares0.txt"
    #else 
        "output/V_shares1.txt"    
    #endif
    ); 
    initialize_matrix(U_share, rng, fu);
    initialize_matrix(V_share, rng, fv);
    cout << "Initialized shared U and V matrices\n";


    // Step 3: load queries and j-shares from files
    ifstream fq("output/queries.txt");
    ifstream fjshares(
    #ifdef ROLE_p0
        "output/party0.jshares"
    #else
        "output/party1.jshares"
    #endif
    );  
    if (!fq.is_open() || !fjshares.is_open()) {
        cout << "Error opening query or jshare files\n";
        co_return;
    }

    // Step 4: for each query, obliviously read v_j and update u_i
    for (size_t query_idx = 0; query_idx < q; ++query_idx) {
        size_t i; 
        fq >> i; 
        vector<uint32_t> j_share(n); 
        for (size_t j = 0; j < n; ++j) {
            fjshares >> j_share[j];     
        }
    
        vector<uint32_t> vj_share = co_await oblivious_read(peer_sock, server_sock ,V_share, j_share);

        vector<uint32_t> u_i_share = U_share[i]; 
        bool isP0 =
        #ifdef ROLE_p0
            true;       
        #else
            false;
        #endif
        vector<uint32_t> inner_share = co_await secure_update_ui(peer_sock, server_sock, u_i_share,vj_share, isP0);
        U_share[i] = inner_share;
        fu << "\n"<< i << " ";
        for (size_t t = 0; t < k; ++t) {
            fu << U_share[i][t] << " ";       
        }

        // ---------------- Barrier sync here ----------------
        #ifdef ROLE_p0
            int ready = 1;
            co_await boost::asio::async_write(peer_sock,
                boost::asio::buffer(&ready, sizeof(ready)), use_awaitable);

            int ack = 0;
            co_await boost::asio::async_read(peer_sock,
                boost::asio::buffer(&ack, sizeof(ack)), use_awaitable);
        #else 
            uint32_t ready = 0;
            uint32_t ack = 0;
            co_await boost::asio::async_read(peer_sock,
                boost::asio::buffer(&ready, sizeof(ready)), use_awaitable);

            ack = 1;
            co_await boost::asio::async_write(peer_sock,
                boost::asio::buffer(&ack, sizeof(ack)), use_awaitable);
        #endif
        co_await send_ack(server_sock);
        cout << "\nCompleted query " << query_idx << " and synced with peer and server" << endl;
       
    }
    fu.flush();
    fv.flush();
    fu.close();
    fv.close();
    co_return;
}

int main(int argc, char** argv) {
    if (argc < 5) {
        cerr << "Usage: ./pB m n k q\n";
        return 1;
    }

    size_t m = stoul(argv[1]);
    size_t n = stoul(argv[2]);
    size_t k = stoul(argv[3]);
    size_t q = stoul(argv[4]);
    cout.setf(ios::unitbuf); 
    boost::asio::io_context io_context(1);
    co_spawn(io_context, run(io_context, m,n,k,q), boost::asio::detached);
    io_context.run();

    return 0;
}
