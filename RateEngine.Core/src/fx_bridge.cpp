// fx_bridge.cpp
#include "fx_bridge.hpp"
#include <mutex>
#include <atomic>
#include <thread>
#include <random>
#include <chrono>
#include <cstring>

static RateStore store;
static PricingEngine engine(store);
static std::mutex mtx;

static std::atomic<bool> feeder_run{ false };
static std::thread feeder_thread;

static int64_t to_ms(std::chrono::steady_clock::time_point tp)
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(tp.time_since_epoch()).count();
}

extern "C"
{
    __declspec(dllexport) void init_engine()
    {
        std::scoped_lock lk(mtx);
        engine.set_usd_symbol("USD");
        engine.set_ttl(std::chrono::milliseconds(3000));
        engine.set_markup_bps(25);
        engine.set_fixed_fee(0.50, 0.50);
    }

    __declspec(dllexport) void update_rate(const char* pair, double bid, double ask)
    {
        std::scoped_lock lk(mtx);
        store.upsert_pair(pair, bid, ask, std::chrono::steady_clock::now());
    }

    __declspec(dllexport) double convert_amount(const char* from, const char* to, double amount)
    {
        std::scoped_lock lk(mtx);
        auto q = engine.price(from, to, amount);
        if (!q) return -1.0;
        return q->converted;
    }

    __declspec(dllexport) int get_quote_full(const char* from, const char* to, double amount, QuoteC* outq)
    {
        if (!outq) return 0;
        std::scoped_lock lk(mtx);
        auto q = engine.price(from, to, amount);
        if (!q) return 0;

        std::memset(outq, 0, sizeof(QuoteC));
        strncpy_s(outq->from, q->from.c_str(), 3);
        strncpy_s(outq->to, q->to.c_str(), 3);
        outq->from[3] = '\0';
        outq->to[3] = '\0';
        outq->amount = q->amount;
        outq->rate_used = q->rate_used;
        outq->converted = q->converted;
        outq->fee_applied = q->fee_applied;
        outq->ts_ms = to_ms(q->ts);
        return 1;
    }

    __declspec(dllexport) void start_random_feeder(
        unsigned long long seed,
        double usdils_mean, double usdils_std,
        double eurusd_mean, double eurusd_std,
        int interval_ms)
    {
        bool expected = false;
        if (!feeder_run.compare_exchange_strong(expected, true)) return;

        feeder_thread = std::thread([=]()
            {
                std::mt19937_64 rng(seed);
                std::normal_distribution<double> d_usdils(usdils_mean, usdils_std);
                std::normal_distribution<double> d_eurusd(eurusd_mean, eurusd_std);

                while (feeder_run.load(std::memory_order_relaxed))
                {
                    auto now = std::chrono::steady_clock::now();

                    double usdils = std::max(1.0, d_usdils(rng));
                    double eurusd = std::max(0.2, d_eurusd(rng));

                    double usdils_bid = usdils;
                    double usdils_ask = usdils + 0.001;

                    double eurusd_bid = eurusd;
                    double eurusd_ask = eurusd + 0.0003;

                    double usdeur_bid = 1.0 / eurusd_ask;
                    double usdeur_ask = 1.0 / eurusd_bid;

                    double eurils_bid = eurusd_bid * usdils_bid;
                    double eurils_ask = eurusd_ask * usdils_ask;

                    {
                        std::scoped_lock lk(mtx);
                        store.upsert_pair("USDILS", usdils_bid, usdils_ask, now);
                        store.upsert_pair("EURUSD", eurusd_bid, eurusd_ask, now);
                        store.upsert_pair("USDEUR", usdeur_bid, usdeur_ask, now);
                        store.upsert_pair("EURILS", eurils_bid, eurils_ask, now);
                    }

                    std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms));
                }
            });
    }

    __declspec(dllexport) void stop_random_feeder()
    {
        bool expected = true;
        if (!feeder_run.compare_exchange_strong(expected, false)) return;
        if (feeder_thread.joinable()) feeder_thread.join();
    }
}
