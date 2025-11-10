// Controllers/QuotesController.cs
using Microsoft.AspNetCore.Mvc;

namespace RateEngine.API;

[ApiController]
[Route("api/[controller]")]
public class QuotesController : ControllerBase
{
    static bool _init;

    static void EnsureInit()
    {
        if (_init) return;
        FxInterop.init_engine();
        _init = true;
    }

    [HttpPost("feeder/start")]
    public IActionResult StartFeeder([FromBody] FeederReq req)
    {
        EnsureInit();
        FxInterop.start_random_feeder(req.seed, req.usdils_mean, req.usdils_std, req.eurusd_mean, req.eurusd_std, req.interval_ms);
        return Ok(new { started = true });
    }

    [HttpPost("feeder/stop")]
    public IActionResult StopFeeder()
    {
        FxInterop.stop_random_feeder();
        return Ok(new { stopped = true });
    }

    [HttpGet("convert")]
    public IActionResult Convert(string from, string to, double amount)
    {
        EnsureInit();
        if (FxInterop.get_quote_full(from, to, amount, out var q) == 0)
            return BadRequest(new { error = "conversion_failed_or_pair_not_found" });

        return Ok(new
        {
            from = q.from,
            to = q.to,
            amount = q.amount,
            rate_used = q.rate_used,
            converted = q.converted,
            fee_applied = q.fee_applied,
            ts_ms = q.ts_ms
        });
    }

    public record FeederReq(ulong seed, double usdils_mean, double usdils_std, double eurusd_mean, double eurusd_std, int interval_ms);
}
