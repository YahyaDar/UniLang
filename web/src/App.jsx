import React, { useCallback, useEffect, useState } from 'react';
import {
  Play,
  Sparkles,
  Rocket,
  ShieldAlert,
  Gauge,
  HeartPulse,
  Cpu,
} from 'lucide-react';
import Editor from './components/Editor';
import SimulationView from './components/SimulationView';
import CompilerXRay from './components/CompilerXRay';

const SCENARIO_ICONS = {
  mars_orbiter_fixed: Rocket,
  mars_orbiter_bug: ShieldAlert,
  projectile_sim: Gauge,
  drug_dosage: HeartPulse,
};

export default function App() {
  const [scenarios, setScenarios] = useState([]);
  const [activeScenarioId, setActiveScenarioId] = useState('mars_orbiter_fixed');
  const [code, setCode] = useState('');
  const [optimizeEnabled, setOptimizeEnabled] = useState(true);
  const [loading, setLoading] = useState(false);
  const [result, setResult] = useState(null);
  const [activeTab, setActiveTab] = useState('opt_ir');
  const [serverError, setServerError] = useState(null);

  const compileAndRun = useCallback(async (sourceCode, optFlag) => {
    setLoading(true);
    setServerError(null);
    try {
      const resp = await fetch('/api/compile', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ code: sourceCode, optimize: optFlag, run: true }),
      });
      const data = await resp.json();
      if (!resp.ok) {
        setServerError(data.error || 'Compilation request failed');
      } else {
        setResult(data);
        if (!data.success) {
          setActiveTab('semantics');
        }
      }
    } catch (err) {
      setServerError(`Cannot reach UniLang backend server (${err.message})`);
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    let cancelled = false;
    async function loadExamples() {
      try {
        const params = new URLSearchParams(window.location.search);
        const paramScenario = params.get('scenario');
        const paramTab = params.get('tab');
        const paramOpt = params.get('opt');
        const initialOpt = paramOpt === '0' || paramOpt === 'false' ? false : true;
        setOptimizeEnabled(initialOpt);
        if (paramTab) setActiveTab(paramTab);

        const resp = await fetch('/api/examples');
        const data = await resp.json();
        if (cancelled) return;
        const list = data.scenarios || [];
        setScenarios(list);
        if (list.length > 0) {
          const initial =
            (paramScenario && list.find((s) => s.id === paramScenario)) || list[0];
          setActiveScenarioId(initial.id);
          setCode(initial.code);
          compileAndRun(initial.code, initialOpt);
        }
      } catch (err) {
        if (!cancelled) {
          setServerError(`Failed to load examples from backend (${err.message})`);
        }
      }
    }
    loadExamples();
    return () => {
      cancelled = true;
    };
  }, [compileAndRun]);

  const handleSelectScenario = (scenario) => {
    setActiveScenarioId(scenario.id);
    setCode(scenario.code);
    if (scenario.id === 'mars_orbiter_bug') {
      setActiveTab('semantics');
    } else if (activeTab === 'semantics') {
      setActiveTab('opt_ir');
    }
    compileAndRun(scenario.code, optimizeEnabled);
  };

  const handleToggleOptimize = () => {
    const next = !optimizeEnabled;
    setOptimizeEnabled(next);
    if (code.trim()) {
      compileAndRun(code, next);
    }
  };

  const activeScenario = scenarios.find((s) => s.id === activeScenarioId);

  return (
    <div className="min-h-screen lg:h-screen flex flex-col bg-[#080c14] text-slate-100 overflow-x-hidden lg:overflow-hidden">
      {/* Top Navigation & Controls Bar */}
      <header className="flex flex-wrap items-center justify-between gap-3 px-4 py-2.5 bg-[#0c1322] border-b border-[#1d2b45] shrink-0">
        {/* Brand */}
        <div className="flex items-center gap-2.5">
          <div className="w-8 h-8 rounded-lg bg-gradient-to-br from-cyan-400 to-violet-500 flex items-center justify-center shadow-[0_0_15px_rgba(34,211,238,0.3)]">
            <Cpu className="w-4.5 h-4.5 text-[#080c14]" />
          </div>
          <div>
            <div className="flex items-center gap-2">
              <h1 className="text-sm font-bold tracking-tight text-white">UniLang</h1>
              <span className="text-[10px] font-mono px-1.5 py-0.5 rounded bg-violet-500/15 text-violet-300 border border-violet-500/30">
                CS424 Compiler Workbench
              </span>
            </div>
            <p className="text-[11px] text-slate-400 leading-none mt-0.5">
              Static Dimensional Safety • Flex + Bison • 3AC Optimizer • Native x86-64
            </p>
          </div>
        </div>

        {/* Scenario Presets */}
        <div className="flex flex-wrap items-center gap-1.5">
          {scenarios.map((s) => {
            const Icon = SCENARIO_ICONS[s.id] || Rocket;
            const isActive = s.id === activeScenarioId;
            const isBug = s.id === 'mars_orbiter_bug';
            return (
              <button
                key={s.id}
                onClick={() => handleSelectScenario(s)}
                title={s.description}
                className={`flex items-center gap-1.5 px-2.5 py-1.5 rounded-lg text-xs font-medium transition border ${
                  isActive
                    ? isBug
                      ? 'bg-rose-500/20 text-rose-200 border-rose-400/60 shadow-[0_0_12px_rgba(244,63,94,0.2)]'
                      : 'bg-cyan-500/15 text-cyan-200 border-cyan-400/60 shadow-[0_0_12px_rgba(34,211,238,0.15)]'
                    : 'bg-[#11192c] text-slate-300 border-[#1f2d47] hover:border-slate-500 hover:text-white'
                }`}
              >
                <Icon className={`w-3.5 h-3.5 ${isBug ? 'text-rose-400' : 'text-cyan-400'}`} />
                <span>{s.shortTitle}</span>
              </button>
            );
          })}
        </div>

        {/* Optimizer Toggle & Run Button */}
        <div className="flex items-center gap-2">
          <button
            onClick={handleToggleOptimize}
            className={`flex items-center gap-1.5 px-3 py-1.5 rounded-lg text-xs font-mono font-semibold border transition ${
              optimizeEnabled
                ? 'bg-emerald-500/15 text-emerald-300 border-emerald-500/40 hover:bg-emerald-500/25'
                : 'bg-amber-500/15 text-amber-300 border-amber-500/40 hover:bg-amber-500/25'
            }`}
            title="Toggle Phase 5 3AC Optimization passes (OFF vs ON)"
          >
            <Sparkles className="w-3.5 h-3.5" />
            <span>OPT: {optimizeEnabled ? 'ON' : 'OFF'}</span>
          </button>

          <button
            onClick={() => compileAndRun(code, optimizeEnabled)}
            disabled={loading}
            className="flex items-center gap-1.5 px-3.5 py-1.5 rounded-lg text-xs font-semibold bg-gradient-to-r from-cyan-500 to-emerald-500 text-slate-950 hover:from-cyan-400 hover:to-emerald-400 disabled:opacity-60 transition shadow-[0_0_16px_rgba(34,211,238,0.3)]"
          >
            <Play className="w-3.5 h-3.5 fill-current" />
            <span>{loading ? 'Running...' : 'Run & Simulate'}</span>
          </button>
        </div>
      </header>

      {/* Server Error Banner */}
      {serverError && (
        <div className="px-4 py-2 bg-rose-950/60 border-b border-rose-500/40 text-xs text-rose-200 font-mono">
          {serverError}
        </div>
      )}

      {/* Split-Screen Workbench */}
      <main className="flex-1 grid grid-cols-1 lg:grid-cols-12 gap-3 p-3 min-h-0 overflow-auto lg:overflow-hidden">
        {/* Left Panel (6 cols): Editor + Live Simulation Output */}
        <section className="lg:col-span-6 flex flex-col gap-3 min-h-0">
          <div className="flex-[1.08] min-h-[260px]">
            <Editor
              code={code}
              onChange={setCode}
              errors={result?.errors || []}
              onRun={() => compileAndRun(code, optimizeEnabled)}
              activeScenarioTitle={activeScenario?.file}
            />
          </div>
          <div className="flex-[0.92] min-h-[270px]">
            <SimulationView
              result={result}
              loading={loading}
              optimizeEnabled={optimizeEnabled}
            />
          </div>
        </section>

        {/* Right Panel (6 cols): 6-Phase Compiler X-Ray */}
        <section className="lg:col-span-6 min-h-[420px] lg:min-h-0">
          <CompilerXRay
            result={result}
            optimizeEnabled={optimizeEnabled}
            activeTab={activeTab}
            onTabChange={setActiveTab}
          />
        </section>
      </main>
    </div>
  );
}
