// main.cpp
#include "fx_bridge.hpp"
#include <iostream>
#include <random>

int main()
{
    RateStore store;
    auto t0 = std::chrono::steady_clock::now();

    store.upsert_pair("USDILS", 3.80, 3.81, t0);
    store.upsert_pair("EURUSD", 1.0850, 1.0852, t0);
    store.upsert_pair("USDEUR", 0.9215, 0.9217, t0);
    store.upsert_pair("EURILS", 4.123, 4.134, t0);

    PricingEngine pe(store);
    pe.set_usd_symbol("USD");
    pe.set_ttl(std::chrono::milliseconds(2000));
    pe.set_markup_bps(25);
    pe.set_fixed_fee(0.50, 0.50);

    std::atomic<bool> run{ true };
    std::thread feeder([&]
        {
            std::mt19937_64 rng(42);
            std::normal_distribution<double> n1(3.80, 0.002);
            std::normal_distribution<double> n2(1.0850, 0.0005);
            while (run.load())
            {
                auto now = std::chrono::steady_clock::now();
                double usd_ils = std::max(3.70, n1(rng));
                double eur_usd = std::max(1.0500, n2(rng));
                store.upsert_pair("USDILS", usd_ils, usd_ils + 0.001, now);
                store.upsert_pair("EURUSD", eur_usd, eur_usd + 0.0003, now);
                store.upsert_pair("USDEUR", 1.0 / (eur_usd + 0.0003), 1.0 / eur_usd, now);
                store.upsert_pair("EURILS", (eur_usd) * (usd_ils), (eur_usd + 0.0003) * (usd_ils + 0.001), now);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });

    for (int i = 0; i < 5; ++i)
    {
        auto q1 = pe.price("USD", "ILS", 250.00);
        auto q2 = pe.price("EUR", "ILS", 150.00);
        auto q3 = pe.price("EUR", "USD", 99.99);
        if (q1) std::cout << "USD->ILS amount=" << q1->amount << " rate=" << q1->rate_used << " out=" << q1->converted << " fee=" << q1->fee_applied << "\n";
        if (q2) std::cout << "EUR->ILS amount=" << q2->amount << " rate=" << q2->rate_used << " out=" << q2->converted << " fee=" << q2->fee_applied << "\n";
        if (q3) std::cout << "EUR->USD amount=" << q3->amount << " rate=" << q3->rate_used << " out=" << q3->converted << " fee=" << q3->fee_applied << "\n";
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
    }

    run.store(false);
    feeder.join();
    return 0;
}
