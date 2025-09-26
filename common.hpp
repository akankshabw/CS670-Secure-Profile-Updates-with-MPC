#pragma once
#include <utility>
#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <iostream>
#include <random>
#include <cstdint>
#include <fstream>
using namespace std;
using boost::asio::awaitable;
using boost::asio::co_spawn;
using boost::asio::detached;
using boost::asio::use_awaitable;
using boost::asio::ip::tcp;
namespace this_coro = boost::asio::this_coro;

const uint32_t MOD = 2147483647; 

inline uint32_t add_mod(uint32_t a, uint32_t b) {
    long long res = (long long)a + b;
    if (res >= MOD) res -= MOD;
    return (uint32_t)res;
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

inline uint32_t random_uint32() {
    static random_device rd;
    static mt19937 gen(rd());
    static uniform_int_distribution<uint32_t> dis;
    return dis(gen)%MOD;
}

struct Triple {
    vector<uint32_t> D;
    vector<uint32_t> t;
    uint32_t alpha;
};

struct QueryTriples {
    vector<Triple> blocks; 
};

inline awaitable<void> send_ack(tcp::socket& sock) {
    uint32_t ack = 1;
    co_await boost::asio::async_write(sock,
        boost::asio::buffer(&ack, sizeof(ack)),
        use_awaitable);
    co_return;
}

inline awaitable<void> recv_ack(tcp::socket& sock) {
    uint32_t ack;
    co_await boost::asio::async_read(sock,
        boost::asio::buffer(&ack, sizeof(ack)),
        use_awaitable);
    co_return;
}

// Dot product of two vectors
inline uint32_t dot(const vector<uint32_t>& a, const vector<uint32_t>& b) {
    uint32_t sum = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        sum = add_mod(sum, mul_mod(a[i] , b[i]));
    }
    return sum;
}

// Helper function for MPC dot product 
awaitable<uint32_t> mpc_dot_product( tcp::socket& peer_sock, const vector<uint32_t>& D_share, const vector<uint32_t>& t_share, const vector<uint32_t>& X_share, const vector<uint32_t>& Y_share, uint32_t alpha) {
    size_t k = X_share.size();

    // Step 1: Pack uint32_to single send buffer
    vector<uint32_t> send_buf(2 * k), recv_buf(2 * k);
    for (size_t i = 0; i < k; ++i) {
        send_buf[i]     = add_mod(D_share[i] , X_share[i]) ;    
        send_buf[i + k] = add_mod(t_share[i] , Y_share[i]) ;   
    }

    // Step 2: Symmetric send/receive with peer
    #ifdef ROLE_p0
        co_await boost::asio::async_write(peer_sock,
            boost::asio::buffer(reinterpret_cast<const char*>(send_buf.data()),
                                send_buf.size() * sizeof(uint32_t)),
            use_awaitable);

        co_await boost::asio::async_read(peer_sock,
            boost::asio::buffer(reinterpret_cast<char*>(recv_buf.data()),
                                recv_buf.size() * sizeof(uint32_t)),
            use_awaitable);
    #else
        co_await boost::asio::async_read(peer_sock,
            boost::asio::buffer(reinterpret_cast<char*>(recv_buf.data()),
                                recv_buf.size() * sizeof(uint32_t)),
            use_awaitable);

        co_await boost::asio::async_write(peer_sock,
            boost::asio::buffer(reinterpret_cast<const char*>(send_buf.data()),
                                send_buf.size() * sizeof(uint32_t)),
            use_awaitable);
    #endif

    // Step 3: Unpack received buffer
    vector<uint32_t> D_other(recv_buf.begin(), recv_buf.begin() + k);
    vector<uint32_t> t_other(recv_buf.begin() + k, recv_buf.end());

    // Step 4: Compute share of dot product
    uint32_t z_share = add_mod(dot(D_share, t_share) , dot(D_share, t_other));
    z_share = sub_mod(z_share , dot(D_other, Y_share));
    z_share = add_mod(z_share ,alpha);
    co_return z_share;
}

// Main MPC function
awaitable<uint32_t> MPC(tcp::socket& peer_sock,tcp::socket& helper_sock, const vector<uint32_t>& D_share,const vector<uint32_t>& t_share ) {
    uint32_t n = D_share.size();

    // --- Step 1: receive shares of D, t, alpha from P2 ---
    vector<uint32_t> D(n), t(n);
    uint32_t alpha;

    co_await boost::asio::async_read(
        helper_sock,
        boost::asio::buffer(reinterpret_cast<char*>(D.data()), n * sizeof(uint32_t)),
        use_awaitable);
    co_await boost::asio::async_read(
        helper_sock,
        boost::asio::buffer(reinterpret_cast<char*>(t.data()), n * sizeof(uint32_t)),
        use_awaitable);
    co_await boost::asio::async_read(
        helper_sock,
        boost::asio::buffer(reinterpret_cast<char*>(&alpha), sizeof(uint32_t)),
        use_awaitable);
   
    // --- Step 2: secure dot product with these shares ---
    uint32_t result = co_await mpc_dot_product(peer_sock, D_share, t_share, D, t, alpha);

    co_return result;
}


// Oblivious read with randomness shares from P2
awaitable<vector<uint32_t>> oblivious_read( tcp::socket& peer_sock, tcp::socket& helper_sock, const vector<vector<uint32_t>>& V_share, const vector<uint32_t>& j_share)
{
    size_t n = V_share.size();
    size_t k = V_share[0].size();
    vector<uint32_t> vj_share(k, 0);

    for (size_t c = 0; c < k; ++c) {
        vector<uint32_t> Vcol_share(n);
        for (size_t row = 0; row < n; ++row) {
            Vcol_share[row] = V_share[row][c];
        }
        vj_share[c] = co_await MPC(peer_sock, helper_sock, Vcol_share, j_share);
    }
    co_return vj_share;
}


// Securely update ui ← ui + vj·δ
awaitable<vector<uint32_t>> secure_update_ui( tcp::socket& peer_sock, tcp::socket& helper_sock, vector<uint32_t>& u_i_share, const vector<uint32_t>& vj_share , bool isP0)
{
    size_t k = u_i_share.size();

    // Step 1: Compute inner product ⟨ui,vj⟩ securely
    uint32_t inner_share = co_await MPC(peer_sock, helper_sock, u_i_share, vj_share);

    // Step 2: Compute δ = 1 − ⟨ui,vj⟩ securely
    uint32_t one_share = isP0 ? 1 : 0;
    uint32_t delta_share = sub_mod(one_share , inner_share);

    // Step 3: Update ui ← ui + vj·δ
    for (size_t t = 0; t < k; ++t) {
        vector<uint32_t> Vj;
        vector<uint32_t> Delta;
        Vj.push_back(vj_share[t]);
        Delta.push_back(delta_share);
        uint32_t prod_share = co_await MPC(peer_sock, helper_sock, Vj, Delta);
        u_i_share[t] = add_mod(u_i_share[t] , prod_share);
    }

    co_return u_i_share;
}

