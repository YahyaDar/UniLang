import React, { useMemo } from 'react';
import {
  ResponsiveContainer,
  AreaChart,
  Area,
  LineChart,
  Line,
  XAxis,
  YAxis,
  CartesianGrid,
  Tooltip,
} from 'recharts';
import {
  ShieldAlert,
  ShieldCheck,
  Activity,
  Cpu,
  Zap,
  Terminal,
  HeartPulse,
  CheckCircle2,
} from 'lucide-react';

function parseDimVector(dimStr) {
  if (!dimStr) return null;
  const m = dimStr.match(/L=(-?\d+),\s*M=(-?\d+),\s*T=(-?\d+)/);
  if (!m) return null;
  return { L: Number(m[1]), M: Number(m[2]), T: Number(m[3]) };
}

function DimVectorChips({ dimStr, compareStr }) {
  const d = parseDimVector(dimStr);
  const c = parseDimVector(compareStr);
  if (!d) return <span className="font-mono text-xs text-slate-400">{dimStr}</span>;
  const axes = ['L', 'M', 'T'];
  return (
    <div className="inline-flex items-center gap-1">
      {axes.map((ax) => {
        const mismatch = c && d[ax] !== c[ax];
        return (
          <span
            key={ax}
            className={`px-1.5 py-0.5 rounded font-mono text-[11px] font-semibold border ${
              mismatch
                ? 'bg-rose-500/25 text-rose-200 border-rose-400/60 shadow-[0_0_8px_rgba(244,63,94,0.3)]'
                : 'bg-slate-800/80 text-slate-300 border-slate-700'
            }`}
          >
            {ax}={d[ax]}
          </span>
        );
      })}
    </div>
  );
}

function formatNum(v) {
  if (typeof v !== 'number' || !Number.isFinite(v)) return String(v);
  if (Math.abs(v) >= 10000) return v.toLocaleString(undefined, { maximumFractionDigits: 1 });
  return v.toLocaleString(undefined, { maximumFractionDigits: 3 });
}

export default function SimulationView({ result, loading, optimizeEnabled }) {
  const execution = result?.execution;
  const metrics = result?.optimization_metrics;
  const asmStats = result?.assembly_stats;
  const channels = execution?.channels || result?.semantics?.emit_channels || [];
  const points = execution?.points || [];

  const chartData = useMemo(() => {
    return points.map((pt, idx) => ({
      idx,
      x: pt[0],
      y1: pt[1],
      y2: pt[2],
      y3: pt[3],
    }));
  }, [points]);

  // Detect Clinical IV Dosage scenario from physical units
  const isClinicalDosage = useMemo(() => {
    const units = channels.map((c) => c.unit);
    return units.includes('mg') || units.includes('mL') || units.includes('hr');
  }, [channels]);

  const clinicalSummary = useMemo(() => {
    if (!isClinicalDosage || !execution?.prints?.length) return null;
    const rate = parseFloat(execution.prints[0]);
    const isSafe = execution.prints[1] === 'true';
    const maxSafe = 50.0;
    const pct = Number.isFinite(rate) ? Math.min(100, Math.max(0, (rate / maxSafe) * 100)) : 0;
    const lastPt = points[points.length - 1];
    return {
      rate,
      isSafe,
      maxSafe,
      pct,
      totalMg: lastPt ? lastPt[1] : null,
      remMl: lastPt ? lastPt[2] : null,
    };
  }, [isClinicalDosage, execution, points]);

  if (loading) {
    return (
      <div className="h-full flex flex-col items-center justify-center bg-[#0c1220] border border-[#1d2b45] rounded-xl p-6 text-slate-400">
        <div className="w-8 h-8 border-2 border-cyan-400 border-t-transparent rounded-full animate-spin mb-3" />
        <p className="text-sm font-medium text-slate-200">Compiling UniLang to native x86-64...</p>
        <p className="text-xs text-slate-500 mt-1">Running 6-phase pipeline & executing native binary</p>
      </div>
    );
  }

  if (!result) {
    return (
      <div className="h-full flex flex-col items-center justify-center bg-[#0c1220] border border-[#1d2b45] rounded-xl p-6 text-slate-400">
        <Activity className="w-8 h-8 text-slate-600 mb-2" />
        <p className="text-sm">Click Run & Simulate to compile and execute.</p>
      </div>
    );
  }

  // Compile-Time Safety Shield when Lex/Parse/Semantic Errors Occur
  if (!result.success) {
    return (
      <div className="h-full flex flex-col bg-[#0c1220] border border-rose-500/40 rounded-xl overflow-hidden">
        <div className="flex items-center justify-between px-4 py-2.5 bg-rose-950/50 border-b border-rose-500/30">
          <div className="flex items-center gap-2">
            <ShieldAlert className="w-4 h-4 text-rose-400" />
            <span className="text-xs font-bold tracking-wide uppercase text-rose-200">
              Compile-Time Dimensional Safety Shield Triggered
            </span>
          </div>
          <span className="text-[10px] font-mono px-2 py-0.5 rounded-full bg-rose-500/20 text-rose-200 border border-rose-400/30">
            0 BYTES EMITTED • STAGE: {(result.stage_failed || 'error').toUpperCase()}
          </span>
        </div>

        <div className="flex-1 overflow-y-auto p-4 space-y-3">
          <div className="rounded-lg bg-rose-950/25 border border-rose-500/20 p-3 text-xs text-rose-100/90 leading-relaxed">
            UniLang refused to generate machine code because physical dimensions failed static
            algebraic verification. Unlike plain <code className="text-rose-200">float</code>{' '}
            compilers, unit mismatches can never reach production hardware.
          </div>

          {(result.errors || []).map((err, idx) => (
            <div
              key={idx}
              className="rounded-lg bg-[#121828] border border-rose-500/30 p-3.5 space-y-2.5"
            >
              <div className="flex items-center justify-between gap-2">
                <span className="text-[11px] font-mono font-semibold px-2 py-0.5 rounded bg-rose-500/20 text-rose-300">
                  {err.stage.toUpperCase()} ERROR • Line {err.line}, Col {err.col}
                </span>
              </div>
              <p className="text-xs font-medium text-slate-100 leading-relaxed">{err.message}</p>
              {err.detail && <p className="text-[11px] text-slate-400">{err.detail}</p>}

              {err.left_dim && err.right_dim && (
                <div className="grid grid-cols-1 sm:grid-cols-2 gap-2 pt-1">
                  <div className="rounded-md bg-[#0b101d] border border-[#1f2d47] p-2.5">
                    <div className="text-[10px] uppercase tracking-wider text-slate-400 mb-1">
                      Left / Target Type
                    </div>
                    <div className="font-mono text-xs text-cyan-300 font-semibold mb-1.5">
                      {err.left_type}
                    </div>
                    <DimVectorChips dimStr={err.left_dim} compareStr={err.right_dim} />
                  </div>
                  <div className="rounded-md bg-[#0b101d] border border-[#1f2d47] p-2.5">
                    <div className="text-[10px] uppercase tracking-wider text-slate-400 mb-1">
                      Right / Source Type
                    </div>
                    <div className="font-mono text-xs text-amber-300 font-semibold mb-1.5">
                      {err.right_type}
                    </div>
                    <DimVectorChips dimStr={err.right_dim} compareStr={err.left_dim} />
                  </div>
                </div>
              )}
            </div>
          ))}
        </div>
      </div>
    );
  }

  const xCh = channels[0] || { label: 'x', unit: '' };
  const y1Ch = channels[1] || { label: 'y1', unit: '' };
  const y2Ch = channels[2] || null;

  const irReduction = metrics ? metrics.reduction_percent.toFixed(1) : '0.0';
  const asmReduction =
    asmStats && asmStats.raw_lines > 0
      ? (((asmStats.raw_lines - asmStats.optimized_lines) / asmStats.raw_lines) * 100).toFixed(1)
      : '0.0';

  return (
    <div className="h-full flex flex-col bg-[#0c1220] border border-[#1d2b45] rounded-xl overflow-hidden">
      {/* Telemetry Header */}
      <div className="flex flex-wrap items-center justify-between gap-2 px-3.5 py-2 bg-[#10182a] border-b border-[#1d2b45]">
        <div className="flex items-center gap-2">
          <ShieldCheck className="w-4 h-4 text-emerald-400" />
          <span className="text-xs font-semibold text-slate-100">
            Live Native Simulation Telemetry
          </span>
          <span className="text-[10px] font-mono px-1.5 py-0.5 rounded bg-emerald-500/15 text-emerald-300 border border-emerald-500/30">
            ZERO-COST UNIT ERASURE
          </span>
        </div>
        <div className="flex items-center gap-2 text-[11px] font-mono text-slate-300">
          <span className="flex items-center gap-1 text-cyan-300">
            <Cpu className="w-3.5 h-3.5" />
            {execution?.ran ? `${execution.exec_time_ms.toFixed(2)} ms` : 'Compiled'}
          </span>
          <span className="text-slate-600">|</span>
          <span className="text-emerald-300">{points.length} pts</span>
        </div>
      </div>

      {/* KPI Metrics Strip */}
      <div className="grid grid-cols-2 sm:grid-cols-4 gap-2 px-3.5 py-2.5 bg-[#0a0f1c] border-b border-[#1a253d]">
        <div className="rounded-lg bg-[#11192c] border border-[#1d2b45] px-2.5 py-1.5">
          <div className="text-[10px] uppercase tracking-wider text-slate-400">IR Instructions</div>
          <div className="font-mono text-xs font-semibold text-slate-100 mt-0.5 flex items-baseline gap-1.5">
            {optimizeEnabled ? (
              <>
                <span className="text-slate-500 line-through">{metrics?.raw_instructions}</span>
                <span className="text-cyan-300">{metrics?.optimized_instructions}</span>
                <span className="text-[10px] text-emerald-400">-{irReduction}%</span>
              </>
            ) : (
              <>
                <span className="text-amber-300">{metrics?.raw_instructions}</span>
                <span className="text-[10px] text-slate-500">OPT OFF</span>
              </>
            )}
          </div>
        </div>

        <div className="rounded-lg bg-[#11192c] border border-[#1d2b45] px-2.5 py-1.5">
          <div className="text-[10px] uppercase tracking-wider text-slate-400">CONV_UNIT Ops</div>
          <div className="font-mono text-xs font-semibold mt-0.5 flex items-baseline gap-1.5">
            {optimizeEnabled ? (
              <>
                <span className="text-amber-400/70 line-through">{metrics?.raw_conv_units}</span>
                <span className="text-emerald-300">{metrics?.optimized_conv_units}</span>
                <span className="text-[10px] text-emerald-400">erased</span>
              </>
            ) : (
              <span className="text-amber-300">{metrics?.raw_conv_units} active</span>
            )}
          </div>
        </div>

        <div className="rounded-lg bg-[#11192c] border border-[#1d2b45] px-2.5 py-1.5">
          <div className="text-[10px] uppercase tracking-wider text-slate-400">x86-64 ASM</div>
          <div className="font-mono text-xs font-semibold mt-0.5 flex items-baseline gap-1.5">
            {optimizeEnabled ? (
              <>
                <span className="text-slate-500 line-through">{asmStats?.raw_lines}</span>
                <span className="text-sky-300">{asmStats?.optimized_lines}L</span>
                <span className="text-[10px] text-emerald-400">-{asmReduction}%</span>
              </>
            ) : (
              <span className="text-amber-300">{asmStats?.raw_lines}L</span>
            )}
          </div>
        </div>

        <div className="rounded-lg bg-[#11192c] border border-[#1d2b45] px-2.5 py-1.5">
          <div className="text-[10px] uppercase tracking-wider text-slate-400">Unit Overhead</div>
          <div className="font-mono text-xs font-semibold text-emerald-300 mt-0.5 flex items-center gap-1">
            <Zap className="w-3 h-3 text-emerald-400" />0 bytes
          </div>
        </div>
      </div>

      {/* Main Simulation Body */}
      <div className="flex-1 overflow-y-auto p-3.5 space-y-3">
        {/* Clinical Infusion Pump Safety Gauge (when Clinical IV Dosage is loaded) */}
        {clinicalSummary && Number.isFinite(clinicalSummary.rate) && (
          <div className="rounded-lg bg-gradient-to-r from-[#101c30] to-[#0f1b2b] border border-cyan-500/30 p-3 space-y-2">
            <div className="flex items-center justify-between">
              <div className="flex items-center gap-2">
                <HeartPulse className="w-4 h-4 text-cyan-400" />
                <span className="text-xs font-semibold text-slate-100">
                  Clinical Infusion Pump Verifier
                </span>
              </div>
              <span
                className={`inline-flex items-center gap-1 text-[10px] font-mono font-semibold px-2 py-0.5 rounded-full border ${
                  clinicalSummary.isSafe
                    ? 'bg-emerald-500/15 text-emerald-300 border-emerald-500/30'
                    : 'bg-rose-500/20 text-rose-300 border-rose-500/30'
                }`}
              >
                <CheckCircle2 className="w-3 h-3" />
                {clinicalSummary.isSafe ? 'SAFE INFUSION RATE' : 'EXCEEDS MAX RATE'}
              </span>
            </div>

            <div className="grid grid-cols-3 gap-2 text-center">
              <div className="rounded bg-[#0a101d] border border-[#1e2c46] py-1.5 px-2">
                <div className="text-[10px] text-slate-400">Pump Rate</div>
                <div className="font-mono text-sm font-bold text-cyan-300">
                  {clinicalSummary.rate.toFixed(2)}{' '}
                  <span className="text-[10px] text-cyan-400/80">mL/hr</span>
                </div>
              </div>
              <div className="rounded bg-[#0a101d] border border-[#1e2c46] py-1.5 px-2">
                <div className="text-[10px] text-slate-400">12h Delivered</div>
                <div className="font-mono text-sm font-bold text-emerald-300">
                  {clinicalSummary.totalMg != null ? clinicalSummary.totalMg.toFixed(1) : '--'}{' '}
                  <span className="text-[10px] text-emerald-400/80">mg</span>
                </div>
              </div>
              <div className="rounded bg-[#0a101d] border border-[#1e2c46] py-1.5 px-2">
                <div className="text-[10px] text-slate-400">Bag Remaining</div>
                <div className="font-mono text-sm font-bold text-amber-300">
                  {clinicalSummary.remMl != null ? clinicalSummary.remMl.toFixed(1) : '--'}{' '}
                  <span className="text-[10px] text-amber-400/80">mL</span>
                </div>
              </div>
            </div>

            <div>
              <div className="flex justify-between text-[10px] font-mono text-slate-400 mb-1">
                <span>0 mL/hr</span>
                <span>Current: {clinicalSummary.rate.toFixed(2)} mL/hr</span>
                <span>Max Safe: {clinicalSummary.maxSafe} mL/hr</span>
              </div>
              <div className="h-2 rounded-full bg-slate-800 overflow-hidden">
                <div
                  className={`h-full rounded-full transition-all duration-500 ${
                    clinicalSummary.isSafe
                      ? 'bg-gradient-to-r from-cyan-400 to-emerald-400'
                      : 'bg-rose-500'
                  }`}
                  style={{ width: `${clinicalSummary.pct}%` }}
                />
              </div>
            </div>
          </div>
        )}

        {/* Charts */}
        {chartData.length > 0 ? (
          <div className={`grid gap-3 ${y2Ch ? 'grid-cols-1 xl:grid-cols-2' : 'grid-cols-1'}`}>
            {/* Primary Chart (Y1 vs X) */}
            <div className="rounded-lg bg-[#0a0f1c] border border-[#1a253d] p-2.5">
              <div className="flex items-center justify-between mb-1.5 px-1">
                <span className="text-[11px] font-semibold text-slate-200 truncate">
                  {y1Ch.label}{' '}
                  <span className="font-mono text-cyan-300">({y1Ch.unit})</span>
                </span>
                <span className="text-[10px] font-mono text-slate-500">
                  vs {xCh.label} ({xCh.unit})
                </span>
              </div>
              <div className="h-44">
                <ResponsiveContainer width="100%" height="100%">
                  <AreaChart data={chartData} margin={{ top: 6, right: 12, left: 0, bottom: 2 }}>
                    <defs>
                      <linearGradient id="gradY1" x1="0" y1="0" x2="0" y2="1">
                        <stop offset="5%" stopColor="#22d3ee" stopOpacity={0.35} />
                        <stop offset="95%" stopColor="#22d3ee" stopOpacity={0.02} />
                      </linearGradient>
                    </defs>
                    <CartesianGrid strokeDasharray="3 3" stroke="#1b2842" />
                    <XAxis
                      dataKey="x"
                      stroke="#64748b"
                      tick={{ fontSize: 10, fill: '#94a3b8' }}
                      tickFormatter={(v) => formatNum(v)}
                    />
                    <YAxis
                      stroke="#64748b"
                      tick={{ fontSize: 10, fill: '#94a3b8' }}
                      width={54}
                      domain={['auto', 'auto']}
                      tickFormatter={(v) => formatNum(v)}
                    />
                    <Tooltip
                      contentStyle={{
                        backgroundColor: '#0e1628',
                        borderColor: '#253759',
                        borderRadius: '8px',
                        fontSize: '11px',
                        fontFamily: 'JetBrains Mono, monospace',
                      }}
                      labelFormatter={(v) => `${xCh.label}: ${formatNum(v)} ${xCh.unit}`}
                      formatter={(v) => [`${formatNum(v)} ${y1Ch.unit}`, y1Ch.label]}
                    />
                    <Area
                      type="monotone"
                      dataKey="y1"
                      stroke="#22d3ee"
                      strokeWidth={2}
                      fill="url(#gradY1)"
                      dot={false}
                      isAnimationActive={false}
                    />
                  </AreaChart>
                </ResponsiveContainer>
              </div>
            </div>

            {/* Secondary Chart (Y2 vs X) */}
            {y2Ch && (
              <div className="rounded-lg bg-[#0a0f1c] border border-[#1a253d] p-2.5">
                <div className="flex items-center justify-between mb-1.5 px-1">
                  <span className="text-[11px] font-semibold text-slate-200 truncate">
                    {y2Ch.label}{' '}
                    <span className="font-mono text-amber-300">({y2Ch.unit})</span>
                  </span>
                  <span className="text-[10px] font-mono text-slate-500">
                    vs {xCh.label} ({xCh.unit})
                  </span>
                </div>
                <div className="h-44">
                  <ResponsiveContainer width="100%" height="100%">
                    <LineChart data={chartData} margin={{ top: 6, right: 12, left: 0, bottom: 2 }}>
                      <CartesianGrid strokeDasharray="3 3" stroke="#1b2842" />
                      <XAxis
                        dataKey="x"
                        stroke="#64748b"
                        tick={{ fontSize: 10, fill: '#94a3b8' }}
                        tickFormatter={(v) => formatNum(v)}
                      />
                      <YAxis
                        stroke="#64748b"
                        tick={{ fontSize: 10, fill: '#94a3b8' }}
                        width={54}
                        domain={['auto', 'auto']}
                        tickFormatter={(v) => formatNum(v)}
                      />
                      <Tooltip
                        contentStyle={{
                          backgroundColor: '#0e1628',
                          borderColor: '#253759',
                          borderRadius: '8px',
                          fontSize: '11px',
                          fontFamily: 'JetBrains Mono, monospace',
                        }}
                        labelFormatter={(v) => `${xCh.label}: ${formatNum(v)} ${xCh.unit}`}
                        formatter={(v) => [`${formatNum(v)} ${y2Ch.unit}`, y2Ch.label]}
                      />
                      <Line
                        type="monotone"
                        dataKey="y2"
                        stroke="#fbbf24"
                        strokeWidth={2}
                        dot={false}
                        isAnimationActive={false}
                      />
                    </LineChart>
                  </ResponsiveContainer>
                </div>
              </div>
            )}
          </div>
        ) : (
          <div className="rounded-lg bg-[#0a0f1c] border border-[#1a253d] p-4 text-center text-xs text-slate-400">
            Program compiled and executed cleanly (no <code className="text-cyan-300">emit_point</code> telemetry emitted).
          </div>
        )}

        {/* Console Output Stream */}
        <div className="rounded-lg bg-[#090e19] border border-[#1a253d] overflow-hidden">
          <div className="flex items-center justify-between px-3 py-1.5 bg-[#0e1526] border-b border-[#1a253d]">
            <div className="flex items-center gap-1.5 text-[11px] font-semibold text-slate-300">
              <Terminal className="w-3.5 h-3.5 text-emerald-400" />
              Native x86-64 Binary Output (<code className="text-slate-400 font-mono">stdout</code>)
            </div>
            <span className="text-[10px] font-mono text-slate-500">
              exit={execution?.exit_code ?? 0} • gcc link={execution?.link_time_ms ?? 0}ms
            </span>
          </div>
          <div className="p-2.5 font-mono text-xs space-y-1 max-h-28 overflow-y-auto">
            {execution?.stderr && (
              <div className="text-rose-400 whitespace-pre-wrap">{execution.stderr}</div>
            )}
            {execution?.prints?.length > 0 ? (
              execution.prints.map((line, i) => (
                <div key={i} className="flex items-center gap-2 text-emerald-300">
                  <span className="text-slate-600 select-none">›</span>
                  <span>{line}</span>
                </div>
              ))
            ) : (
              <span className="text-slate-500">No print() output.</span>
            )}
          </div>
        </div>
      </div>
    </div>
  );
}
