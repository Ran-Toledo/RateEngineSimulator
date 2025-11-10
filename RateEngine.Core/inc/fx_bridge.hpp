// fx_bridge.hpp
#pragma once
#include <string>
#include <unordered_map>
#include <memory>
#include <shared_mutex>
#include <atomic>
#include <chrono>
#include <cmath>
#include <optional>
#include <vector>
#include <thread>
#include <cstdint>

extern "C"
{
    struct QuoteC
    {
        char from[4];
        char to[4];
        double amount;
        double rate_used;
        double converted;
        double fee_applied;
        int64_t ts_ms;
    };
}

struct Rate
{
    double bid;
    double ask;
    std::chrono::steady_clock::time_point ts;
};

struct Quote
{
    std::string from;
    std::string to;
    double amount;
    double rate_used;
    double converted;
    double fee_applied;
    std::chrono::steady_clock::time_point ts;
};

class RateStore
{
public:
    void upsert_pair(const std::string& pair, double bid, double ask, std::chrono::steady_clock::time_point ts)
    {
        auto r = std::make_shared<const Rate>(Rate{ bid, ask, ts });
        {
            std::unique_lock lk(mut_);
            auto& slot = map_[pair];
            slot.store(r, std::memory_order_release);
        }
    }

    std::shared_ptr<const Rate> get(const std::string& pair) const
    {
        std::shared_lock lk(mut_);
        auto it = map_.find(pair);
        if (it == map_.end()) return {};
        return it->second.load(std::memory_order_acquire);
    }

private:
    mutable std::shared_mutex mut_;
    std::unordered_map<std::string, std::atomic<std::shared_ptr<const Rate>>> map_;
};

class PricingEngine
{
public:
    PricingEngine(const RateStore& rs) : rs_(rs)
    {
        minor_["USD"] = 2; minor_["EUR"] = 2; minor_["ILS"] = 2; minor_["JPY"] = 0; minor_["GBP"] = 2;
    }

    void set_ttl(std::chrono::milliseconds ttl)
    {
        ttl_ = ttl;
    }

    void set_usd_symbol(const std::string& sym)
    {
        usd_ = sym;
    }

    void set_markup_bps(int bps)
    {
        markup_bps_ = bps;
    }

    void set_fixed_fee(double fee, double min_fee)
    {
        fixed_fee_ = fee;
        min_fee_ = min_fee;
    }

    std::optional<Quote> price(const std::string& from, const std::string& to, double amount) const
    {
        if (from == to) return Quote{ from, to, amount, 1.0, round_to_minor(to, amount), 0.0, now() };
        auto q = direct_quote(from, to, amount);
        if (q) return q;
        if (from != usd_ && to != usd_) return triangulated_quote(from, to, amount);
        return {};
    }

private:
    const RateStore& rs_;
    std::unordered_map<std::string, int> minor_;
    std::string usd_ = "USD";
    std::chrono::milliseconds ttl_{ 1500 };
    int markup_bps_{ 30 };
    double fixed_fee_{ 0.0 };
    double min_fee_{ 0.0 };

    static std::chrono::steady_clock::time_point now()
    {
        return std::chrono::steady_clock::now();
    }

    static std::string pair_key(const std::string& from, const std::string& to)
    {
        return from + to;
    }

    bool fresh(const std::shared_ptr<const Rate>& r) const
    {
        if (!r) return false;
        return (now() - r->ts) <= ttl_;
    }

    double apply_markup(double px) const
    {
        double m = markup_bps_ / 10000.0;
        return px * (1.0 + m);
    }

    double round_to_minor(const std::string& ccy, double v) const
    {
        auto it = minor_.find(ccy);
        int m = (it == minor_.end()) ? 2 : it->second;
        double p = std::pow(10.0, m);
        return std::round(v * p) / p;
    }

    std::optional<Quote> direct_quote(const std::string& from, const std::string& to, double amount) const
    {
        if (amount <= 0.0) return {};

        auto r = rs_.get(pair_key(from, to));
        double px = 0.0;

        if (fresh(r))
        {
            px = r->bid;
        }
        else
        {
            auto inv = rs_.get(pair_key(to, from));
            if (!fresh(inv)) return {};
            px = 1.0 / inv->ask;
        }

        double pxm = apply_markup(px);
        double fee = std::max(fixed_fee_, min_fee_);
        double gross = amount * pxm;
        double net = std::max(0.0, gross - fee);
        double converted = round_to_minor(to, net);

        return Quote{ from, to, amount, pxm, converted, fee, now() };
    }


    std::optional<Quote> triangulated_quote(const std::string& from, const std::string& to, double amount) const
    {
        auto a = rs_.get(pair_key(from, usd_));
        auto b = rs_.get(pair_key(usd_, to));
        if (!fresh(a) || !fresh(b)) return {};
        double px = a->bid * b->bid;
        double pxm = apply_markup(px);
        double fee = std::max(fixed_fee_, min_fee_);
        double converted = round_to_minor(to, amount * pxm - fee);
        return Quote{ from, to, amount, pxm, converted, fee, now() };
    }
};
