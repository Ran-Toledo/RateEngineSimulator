// Interop/FxInterop.cs
using System;
using System.IO;
using System.Runtime.InteropServices;

namespace RateEngine.API;

[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
internal struct QuoteC
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 4)]
    public string from;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 4)]
    public string to;
    public double amount;
    public double rate_used;
    public double converted;
    public double fee_applied;
    public long ts_ms;
}

internal static class FxInterop
{
    static FxInterop()
    {
        var baseDir = AppContext.BaseDirectory;
        var nativePath = RuntimeInformation.IsOSPlatform(OSPlatform.Windows)
            ? Path.Combine(baseDir, "fx_bridge.dll")
            : Path.Combine(baseDir, "libfx_bridge.so");

        NativeLibrary.SetDllImportResolver(typeof(FxInterop).Assembly, (name, asm, path) =>
        {
            if (name is "fx_bridge" or "fx_bridge.dll" or "libfx_bridge.so")
                if (NativeLibrary.TryLoad(nativePath, out var handle)) return handle;
            return IntPtr.Zero;
        });
    }

    [DllImport("fx_bridge", EntryPoint = "init_engine", CallingConvention = CallingConvention.Cdecl)]
    public static extern void init_engine();

    [DllImport("fx_bridge", EntryPoint = "update_rate", CallingConvention = CallingConvention.Cdecl)]
    public static extern void update_rate(string pair, double bid, double ask);

    [DllImport("fx_bridge", EntryPoint = "convert_amount", CallingConvention = CallingConvention.Cdecl)]
    public static extern double convert_amount(string from, string to, double amount);

    [DllImport("fx_bridge", EntryPoint = "get_quote_full", CallingConvention = CallingConvention.Cdecl)]
    public static extern int get_quote_full(string from, string to, double amount, out QuoteC quote);

    [DllImport("fx_bridge", EntryPoint = "start_random_feeder", CallingConvention = CallingConvention.Cdecl)]
    public static extern void start_random_feeder(ulong seed, double usdils_mean, double usdils_std, double eurusd_mean, double eurusd_std, int interval_ms);

    [DllImport("fx_bridge", EntryPoint = "stop_random_feeder", CallingConvention = CallingConvention.Cdecl)]
    public static extern void stop_random_feeder();
}
