#include "common.hpp"
#include <boost/asio.hpp>
#include <iostream>
#include <random>
using namespace std;

using boost::asio::ip::tcp;



// ----------------------- Helper functions -----------------------

// Run multiple coroutines in parallel
template <typename... Fs>
void run_in_parallel(boost::asio::io_context& io, Fs&&... funcs) {
    (boost::asio::co_spawn(io, funcs, boost::asio::detached), ...);
}

// Generate one triple of given length
pair<Triple, Triple> generate_triple(size_t len) {
    vector<uint32_t> X0(len), X1(len), Y0(len), Y1(len);
    uint32_t alpha0 = 0, alpha1 = 0;

    for (size_t i = 0; i < len; i++) {
        uint32_t Dfull = random_uint32();
        uint32_t tfull = random_uint32();
        uint32_t D0 = random_uint32();
        uint32_t t0 = random_uint32();
        uint32_t D1 = Dfull - D0;
        uint32_t t1 = tfull - t0;

        X0[i] = D0; Y0[i] = t0;
        X1[i] = D1; Y1[i] = t1;

        alpha0 = add_mod(alpha0, mul_mod(D0 , t1));
        alpha1 =add_mod(alpha1, mul_mod(D1, t0)); 
    }

    uint32_t r = random_uint32();
    alpha0 = add_mod(alpha0, r);
    alpha1 = sub_mod(alpha1, r);

    Triple triple0{X0, Y0, alpha0};
    Triple triple1{X1, Y1, alpha1};
    return {triple0, triple1};
}

awaitable<void> send_query(tcp::socket& sock, const QueryTriples& q) {
    for (auto& block : q.blocks) {
        co_await boost::asio::async_write(sock,
            boost::asio::buffer(block.D.data(), block.D.size() * sizeof(uint32_t)),
            use_awaitable);
        co_await boost::asio::async_write(sock,
            boost::asio::buffer(block.t.data(), block.t.size() * sizeof(uint32_t)),
            use_awaitable);
        co_await boost::asio::async_write(sock,
            boost::asio::buffer(&block.alpha, sizeof(uint32_t)),
            use_awaitable);
    }
    co_return;
}

awaitable<void> run_server(tcp::socket& socket_p0, tcp::socket& socket_p1,
                           size_t m, size_t n, size_t k, size_t q) {
    for (size_t query = 0; query < q; ++query) {
        QueryTriples qb0, qb1;

        // --- 1. Oblivious read triples: n*k
        for (size_t c = 0; c < k; ++c) {
            auto [t0, t1] = generate_triple(n); 
            qb0.blocks.push_back(t0);
            qb1.blocks.push_back(t1);
        }

        // --- 2. Triple for <ui, vj>
        auto [t0, t1] = generate_triple(k);
        qb0.blocks.push_back(t0);
        qb1.blocks.push_back(t1);

        // --- 3. vj·δ triples (k scalars)
        for (size_t t = 0; t < k; ++t) {
            auto [s0, s1] = generate_triple(1);
            qb0.blocks.push_back(s0);
            qb1.blocks.push_back(s1);
        }

        co_await send_query(socket_p0, qb0);
        co_await send_query(socket_p1, qb1);

        co_await recv_ack(socket_p0);
        co_await recv_ack(socket_p1);
    }
    co_return;
}


// ------------------------- Main protocol -------------------------
int main(int argc, char** argv) {
    try {
        size_t m = stoul(argv[1]);
        size_t n = stoul(argv[2]);
        size_t k = stoul(argv[3]);
        size_t q = stoul(argv[4]);
        boost::asio::io_context io_context;

        tcp::acceptor acceptor(io_context, tcp::endpoint(tcp::v4(), 9002));

        // Accept clients
        tcp::socket socket_p1(io_context);
        acceptor.accept(socket_p1);

        tcp::socket socket_p0(io_context);
        acceptor.accept(socket_p0);

        // --- Phase 1: seeds for U,V ---
        uint32_t seed = random_uint32();
        uint32_t seed_p0 = add_mod(seed,1);   
        uint32_t seed_p1 = add_mod(seed , 2);
        
        co_spawn(io_context,
        [&]() -> awaitable<void> {
            //----- Phase 1: Send seeds to P0 and P1 -------------------
            co_await boost::asio::async_write(socket_p0,
                boost::asio::buffer(&seed_p0, sizeof(uint32_t)), use_awaitable);
            co_await boost::asio::async_write(socket_p1,
                boost::asio::buffer(&seed_p1, sizeof(uint32_t)), use_awaitable);

            // --- Phase 2: run server to send triples for q queries ---
            co_await run_server(socket_p0, socket_p1, m, n, k, q);
            co_return;
        }(),
        detached);
        io_context.run();

    } catch (exception& e) {
        cerr << "Exception in P2: " << e.what() << "\n";
    }
}
