import React, { useMemo, useState } from 'react';
import {
  ChevronRight,
  ChevronDown,
  Copy,
  Check,
  Search,
  Sparkles,
  Layers,
  Cpu,
  GitBranch,
  Scale,
  Code2,
  ListTree,
} from 'lucide-react';

const CATEGORY_STYLE = {
  KEYWORD: 'bg-violet-500/15 text-violet-300 border-violet-500/30',
  UNIT: 'bg-amber-500/15 text-amber-300 border-amber-500/30',
  LITERAL: 'bg-emerald-500/15 text-emerald-300 border-emerald-500/30',
  IDENT: 'bg-cyan-500/15 text-cyan-300 border-cyan-500/30',
  OPERATOR: 'bg-sky-500/15 text-sky-300 border-sky-500/30',
  PUNCT: 'bg-slate-700/40 text-slate-400 border-slate-600/40',
};

function TokensTab({ tokens = [] }) {
  const [filterCat, setFilterCat] = useState('ALL');
  const [query, setQuery] = useState('');

  const filtered = useMemo(() => {
    return tokens.filter((t) => {
      if (filterCat !== 'ALL' && t.category !== filterCat) return false;
      if (query.trim()) {
        const q = query.toLowerCase();
        return (
          t.lexeme.toLowerCase().includes(q) ||
          t.type.toLowerCase().includes(q)
        );
      }
      return true;
    });
  }, [tokens, filterCat, query]);

  const cats = ['ALL', 'UNIT', 'KEYWORD', 'IDENT', 'LITERAL', 'OPERATOR', 'PUNCT'];

  return (
    <div className="flex flex-col h-full">
      <div className="flex flex-wrap items-center gap-2 p-3 border-b border-[#1a253d] bg-[#0a0f1c]">
        <div className="relative flex-1 min-w-[140px]">
          <Search className="w-3.5 h-3.5 text-slate-500 absolute left-2.5 top-2" />
          <input
            type="text"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Filter lexeme or token..."
            className="w-full pl-8 pr-2.5 py-1 text-xs rounded-md bg-[#11192c] border border-[#1f2d47] text-slate-200 placeholder:text-slate-500 outline-none focus:border-cyan-500/50"
          />
        </div>
        <div className="flex flex-wrap gap-1">
          {cats.map((c) => (
            <button
              key={c}
              onClick={() => setFilterCat(c)}
              className={`px-2 py-0.5 rounded text-[10px] font-mono border transition ${
                filterCat === c
                  ? 'bg-cyan-500/20 text-cyan-200 border-cyan-400/50'
                  : 'bg-[#11192c] text-slate-400 border-[#1f2d47] hover:text-slate-200'
              }`}
            >
              {c}
            </button>
          ))}
        </div>
      </div>

      <div className="flex-1 overflow-auto">
        <table className="w-full text-left border-collapse font-mono text-xs">
          <thead className="sticky top-0 bg-[#10182a] text-[10px] uppercase tracking-wider text-slate-400 border-b border-[#1d2b45]">
            <tr>
              <th className="py-2 px-3 w-12">#</th>
              <th className="py-2 px-3">Token Type</th>
              <th className="py-2 px-3">Category</th>
              <th className="py-2 px-3">Lexeme</th>
              <th className="py-2 px-3 text-right">Loc</th>
            </tr>
          </thead>
          <tbody className="divide-y divide-[#152036]">
            {filtered.map((t, i) => (
              <tr key={i} className="hover:bg-[#121c30]/70">
                <td className="py-1.5 px-3 text-slate-500">{i + 1}</td>
                <td className="py-1.5 px-3 text-slate-200">{t.type}</td>
                <td className="py-1.5 px-3">
                  <span
                    className={`px-1.5 py-0.5 rounded text-[10px] border ${
                      CATEGORY_STYLE[t.category] || CATEGORY_STYLE.PUNCT
                    }`}
                  >
                    {t.category}
                  </span>
                </td>
                <td className="py-1.5 px-3 text-cyan-300 font-semibold">{t.lexeme}</td>
                <td className="py-1.5 px-3 text-right text-slate-500">
                  {t.line}:{t.col}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
}

function ASTNodeView({ node, label, depth = 0, forceExpand }) {
  const [open, setOpen] = useState(depth < 3);

  const isExpanded = forceExpand !== null ? forceExpand : open;

  if (node === null || node === undefined) return null;

  if (Array.isArray(node)) {
    if (node.length === 0) return null;
    return (
      <div className="ml-3 border-l border-[#1c2944] pl-2.5 my-0.5">
        <button
          onClick={() => setOpen((o) => !o)}
          className="flex items-center gap-1 text-[11px] font-mono text-slate-400 hover:text-slate-200 py-0.5"
        >
          {isExpanded ? <ChevronDown className="w-3 h-3" /> : <ChevronRight className="w-3 h-3" />}
          <span>{label}</span>
          <span className="text-[10px] text-slate-500">[{node.length}]</span>
        </button>
        {isExpanded &&
          node.map((child, idx) => (
            <ASTNodeView
              key={idx}
              node={child}
              label={`#${idx}`}
              depth={depth + 1}
              forceExpand={forceExpand}
            />
          ))}
      </div>
    );
  }

  if (typeof node !== 'object') return null;

  const title = node.node || label || 'Node';
  const isUnitConv = title === 'UnitConvert';

  const scalarMeta = [];
  const childEntries = [];
  for (const [k, v] of Object.entries(node)) {
    if (k === 'node' || k === 'line' || k === 'col' || k === 'type' || k === 'dim') continue;
    if (v !== null && typeof v === 'object') {
      childEntries.push([k, v]);
    } else if (v !== null && v !== undefined && v !== '') {
      scalarMeta.push([k, v]);
    }
  }

  const hasChildren = childEntries.length > 0;

  return (
    <div className={depth > 0 ? 'ml-3 border-l border-[#1c2944] pl-2.5 my-0.5' : ''}>
      <div
        onClick={() => hasChildren && setOpen((o) => !o)}
        className={`flex flex-wrap items-center gap-1.5 py-1 px-1.5 rounded font-mono text-xs ${
          hasChildren ? 'cursor-pointer hover:bg-[#131d33]' : ''
        } ${isUnitConv ? 'bg-amber-500/10 border border-amber-500/30' : ''}`}
      >
        {hasChildren ? (
          isExpanded ? (
            <ChevronDown className="w-3.5 h-3.5 text-slate-400 shrink-0" />
          ) : (
            <ChevronRight className="w-3.5 h-3.5 text-slate-400 shrink-0" />
          )
        ) : (
          <span className="w-3.5 h-3.5 inline-block shrink-0" />
        )}

        {label && !label.startsWith('#') && (
          <span className="text-[10px] text-slate-500">{label}:</span>
        )}

        <span
          className={`font-semibold ${
            isUnitConv
              ? 'text-amber-300'
              : title.includes('Decl') || title === 'Program'
              ? 'text-violet-300'
              : title.includes('Stmt') || title === 'Block'
              ? 'text-sky-300'
              : 'text-cyan-300'
          }`}
        >
          {title}
        </span>

        {scalarMeta.map(([k, v]) => (
          <span key={k} className="text-[11px] text-slate-300">
            <span className="text-slate-500">{k}=</span>
            <span className="text-emerald-300">{String(v)}</span>
          </span>
        ))}

        {node.type && (
          <span className="text-[10px] px-1.5 py-0.5 rounded bg-cyan-500/15 text-cyan-200 border border-cyan-500/25">
            {node.type}
          </span>
        )}

        {node.dim && (
          <span className="text-[10px] text-slate-400">{node.dim}</span>
        )}
      </div>

      {hasChildren &&
        isExpanded &&
        childEntries.map(([k, v]) => (
          <ASTNodeView
            key={k}
            node={v}
            label={k}
            depth={depth + 1}
            forceExpand={forceExpand}
          />
        ))}
    </div>
  );
}

function ASTTab({ ast }) {
  const [forceExpand, setForceExpand] = useState(null);

  if (!ast) {
    return (
      <div className="p-6 text-center text-xs text-slate-400">
        No AST available (fix syntax errors first).
      </div>
    );
  }

  return (
    <div className="flex flex-col h-full">
      <div className="flex items-center justify-between px-3.5 py-2 bg-[#0a0f1c] border-b border-[#1a253d]">
        <span className="text-[11px] text-slate-400">
          Typed Abstract Syntax Tree (Bison LALR(1) + Semantic Annotations)
        </span>
        <div className="flex items-center gap-1.5">
          <button
            onClick={() => setForceExpand(true)}
            className="px-2 py-0.5 text-[10px] font-mono rounded bg-[#11192c] border border-[#1f2d47] text-slate-300 hover:text-cyan-300"
          >
            Expand All
          </button>
          <button
            onClick={() => setForceExpand(false)}
            className="px-2 py-0.5 text-[10px] font-mono rounded bg-[#11192c] border border-[#1f2d47] text-slate-300 hover:text-cyan-300"
          >
            Collapse
          </button>
        </div>
      </div>
      <div className="flex-1 overflow-auto p-3">
        <ASTNodeView node={ast} depth={0} forceExpand={forceExpand} />
      </div>
    </div>
  );
}

function SemanticsTab({ semantics }) {
  if (!semantics) {
    return (
      <div className="p-6 text-center text-xs text-slate-400">
        Semantic analysis did not run yet.
      </div>
    );
  }

  const { symbols = [], structs = [], conversions = [], errors = [] } = semantics;

  return (
    <div className="h-full overflow-auto p-3.5 space-y-4">
      {/* Auto-Inserted Unit Conversions */}
      <div>
        <div className="flex items-center justify-between mb-2">
          <h3 className="text-xs font-semibold text-amber-300 uppercase tracking-wider">
            Automatic Unit Conversions Inserted ({conversions.length})
          </h3>
        </div>
        {conversions.length > 0 ? (
          <div className="rounded-lg border border-[#1d2b45] overflow-hidden">
            <table className="w-full text-left font-mono text-xs border-collapse">
              <thead className="bg-[#10182a] text-[10px] uppercase text-slate-400 border-b border-[#1d2b45]">
                <tr>
                  <th className="py-1.5 px-2.5">Line</th>
                  <th className="py-1.5 px-2.5">Conversion</th>
                  <th className="py-1.5 px-2.5">Scale Factor</th>
                  <th className="py-1.5 px-2.5">Dimension</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-[#152036]">
                {conversions.map((c, i) => (
                  <tr key={i} className="bg-[#0b1120] hover:bg-[#121c30]">
                    <td className="py-1.5 px-2.5 text-slate-500">L{c.line}</td>
                    <td className="py-1.5 px-2.5">
                      <span className="text-amber-300">&lt;{c.from_unit}&gt;</span>
                      <span className="text-slate-500 mx-1.5">→</span>
                      <span className="text-emerald-300">&lt;{c.to_unit}&gt;</span>
                    </td>
                    <td className="py-1.5 px-2.5 text-cyan-300">×{Number(c.factor).toPrecision(7)}</td>
                    <td className="py-1.5 px-2.5 text-slate-400">{c.dim_str}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        ) : (
          <div className="text-xs text-slate-500 italic">No scale conversions needed.</div>
        )}
      </div>

      {/* Scoped Symbol Table */}
      <div>
        <h3 className="text-xs font-semibold text-cyan-300 uppercase tracking-wider mb-2">
          Scoped Symbol Table & Dimensional Vectors ({symbols.length})
        </h3>
        <div className="rounded-lg border border-[#1d2b45] overflow-hidden">
          <table className="w-full text-left font-mono text-xs border-collapse">
            <thead className="bg-[#10182a] text-[10px] uppercase text-slate-400 border-b border-[#1d2b45]">
              <tr>
                <th className="py-1.5 px-2.5">Symbol</th>
                <th className="py-1.5 px-2.5">Scope</th>
                <th className="py-1.5 px-2.5">Type</th>
                <th className="py-1.5 px-2.5">Dim [L, M, T]</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-[#152036]">
              {symbols.map((s, i) => (
                <tr key={i} className="bg-[#0b1120] hover:bg-[#121c30]">
                  <td className="py-1.5 px-2.5">
                    <span className="text-slate-100 font-semibold">{s.name}</span>
                    {s.kind.includes('let') && (
                      <span className="ml-1.5 text-[9px] px-1 py-0.5 rounded bg-violet-500/20 text-violet-300">
                        inferred
                      </span>
                    )}
                  </td>
                  <td className="py-1.5 px-2.5 text-slate-400 text-[11px]">{s.scope}</td>
                  <td className="py-1.5 px-2.5 text-cyan-300">{s.type}</td>
                  <td className="py-1.5 px-2.5 text-amber-300/90 text-[11px]">{s.dim_str}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>

      {/* Struct Layouts */}
      {structs.length > 0 && (
        <div>
          <h3 className="text-xs font-semibold text-teal-300 uppercase tracking-wider mb-2">
            Struct Memory Layouts ({structs.length})
          </h3>
          <div className="grid grid-cols-1 gap-2">
            {structs.map((st, idx) => (
              <div key={idx} className="rounded-lg bg-[#0b1120] border border-[#1d2b45] p-2.5">
                <div className="flex items-center justify-between mb-1.5">
                  <span className="font-mono text-xs font-semibold text-teal-300">
                    struct {st.name}
                  </span>
                  <span className="font-mono text-[10px] text-slate-400">
                    sizeof = {st.total_bytes} bytes
                  </span>
                </div>
                <div className="space-y-1 font-mono text-[11px]">
                  {st.fields.map((f, fi) => (
                    <div
                      key={fi}
                      className="flex items-center justify-between bg-[#11192c] px-2 py-1 rounded"
                    >
                      <span>
                        <span className="text-slate-500">+{f.offset}B</span>{' '}
                        <span className="text-slate-200">{f.name}</span>:{' '}
                        <span className="text-cyan-300">{f.type}</span>
                      </span>
                      <span className="text-amber-300/80">{f.dim_str || '-'}</span>
                    </div>
                  ))}
                </div>
              </div>
            ))}
          </div>
        </div>
      )}

      {errors.length > 0 && (
        <div className="rounded-lg bg-rose-950/30 border border-rose-500/30 p-3 space-y-1.5">
          <div className="text-xs font-semibold text-rose-300">
            Semantic Diagnostics ({errors.length})
          </div>
          {errors.map((e, i) => (
            <div key={i} className="font-mono text-[11px] text-rose-200">
              L{e.line}:C{e.col} — {e.message}
            </div>
          ))}
        </div>
      )}
    </div>
  );
}

function RawIRTab({ rawIr = [] }) {
  if (!rawIr.length) {
    return <div className="p-6 text-center text-xs text-slate-400">No IR generated.</div>;
  }

  // Group by function
  const groups = useMemo(() => {
    const map = [];
    for (const ins of rawIr) {
      if (!map.length || map[map.length - 1].func !== ins.func) {
        map.push({ func: ins.func, items: [] });
      }
      map[map.length - 1].items.push(ins);
    }
    return map;
  }, [rawIr]);

  return (
    <div className="h-full overflow-auto p-3 space-y-3 font-mono text-xs">
      {groups.map((g, gi) => (
        <div key={gi} className="rounded-lg border border-[#1d2b45] overflow-hidden bg-[#0a0f1c]">
          <div className="px-3 py-1.5 bg-[#10182a] border-b border-[#1d2b45] text-violet-300 font-semibold flex justify-between">
            <span>func {g.func}()</span>
            <span className="text-[10px] text-slate-500">{g.items.length} instructions</span>
          </div>
          <div className="divide-y divide-[#131d32]">
            {g.items.map((ins) => {
              const isConv = ins.op === 'CONV_UNIT';
              const isLabel = ins.op === 'LABEL';
              return (
                <div
                  key={ins.id}
                  className={`flex items-center justify-between px-3 py-1 ${
                    isConv
                      ? 'bg-amber-500/15 border-l-2 border-amber-400'
                      : isLabel
                      ? 'bg-[#0e1628]'
                      : 'hover:bg-[#111a2e]'
                  }`}
                >
                  <div className="flex items-center gap-3 min-w-0">
                    <span className="w-6 text-right text-slate-600 select-none text-[10px]">
                      {ins.id}
                    </span>
                    <span
                      className={
                        isConv
                          ? 'text-amber-300 font-semibold'
                          : isLabel
                          ? 'text-sky-300 font-semibold'
                          : 'text-slate-200'
                      }
                    >
                      {ins.text}
                    </span>
                  </div>
                  {ins.comment && (
                    <span className="text-[10px] text-slate-400 ml-3 shrink-0">
                      ; {ins.comment}
                    </span>
                  )}
                </div>
              );
            })}
          </div>
        </div>
      ))}
    </div>
  );
}

function OptimizedIRTab({ diff = [], metrics }) {
  const [onlyChanged, setOnlyChanged] = useState(false);

  const rows = useMemo(() => {
    return onlyChanged ? diff.filter((r) => r.status !== 'kept') : diff;
  }, [diff, onlyChanged]);

  if (!metrics) {
    return <div className="p-6 text-center text-xs text-slate-400">No optimization data available.</div>;
  }

  const badgeFor = (status) => {
    switch (status) {
      case 'folded':
        return 'bg-emerald-500/20 text-emerald-300 border-emerald-500/40';
      case 'simplified':
        return 'bg-sky-500/20 text-sky-300 border-sky-500/40';
      case 'eliminated':
        return 'bg-rose-500/20 text-rose-300 border-rose-500/40';
      default:
        return 'bg-slate-800 text-slate-400 border-slate-700';
    }
  };

  return (
    <div className="flex flex-col h-full">
      {/* Metrics Cards */}
      <div className="grid grid-cols-5 gap-1.5 p-2.5 bg-[#0a0f1c] border-b border-[#1a253d] text-center">
        <div className="rounded bg-[#11192c] border border-[#1d2b45] py-1.5 px-1">
          <div className="text-[9px] uppercase text-slate-400">Conv Folded</div>
          <div className="font-mono text-sm font-bold text-emerald-300">{metrics.conv_folded}</div>
        </div>
        <div className="rounded bg-[#11192c] border border-[#1d2b45] py-1.5 px-1">
          <div className="text-[9px] uppercase text-slate-400">Round-Trips</div>
          <div className="font-mono text-sm font-bold text-amber-300">
            {metrics.redundant_conv_eliminated}
          </div>
        </div>
        <div className="rounded bg-[#11192c] border border-[#1d2b45] py-1.5 px-1">
          <div className="text-[9px] uppercase text-slate-400">Const Fold</div>
          <div className="font-mono text-sm font-bold text-cyan-300">{metrics.constants_folded}</div>
        </div>
        <div className="rounded bg-[#11192c] border border-[#1d2b45] py-1.5 px-1">
          <div className="text-[9px] uppercase text-slate-400">Algebraic</div>
          <div className="font-mono text-sm font-bold text-sky-300">
            {metrics.algebraic_simplified}
          </div>
        </div>
        <div className="rounded bg-[#11192c] border border-[#1d2b45] py-1.5 px-1">
          <div className="text-[9px] uppercase text-slate-400">DCE Removed</div>
          <div className="font-mono text-sm font-bold text-rose-300">
            {metrics.dead_code_eliminated}
          </div>
        </div>
      </div>

      {/* Filter Bar */}
      <div className="flex items-center justify-between px-3 py-1.5 bg-[#0e1526] border-b border-[#1a253d] text-[11px]">
        <span className="text-slate-300 font-mono">
          {metrics.raw_instructions} →{' '}
          <span className="text-emerald-300 font-semibold">{metrics.optimized_instructions}</span>{' '}
          instructions ({metrics.reduction_percent.toFixed(1)}% reduction, {metrics.passes_run}{' '}
          passes)
        </span>
        <label className="flex items-center gap-1.5 text-slate-400 cursor-pointer select-none">
          <input
            type="checkbox"
            checked={onlyChanged}
            onChange={(e) => setOnlyChanged(e.target.checked)}
            className="accent-cyan-400"
          />
          Changed only
        </label>
      </div>

      {/* Side-by-Side Diff Table */}
      <div className="flex-1 overflow-auto">
        <table className="w-full text-left font-mono text-[11px] border-collapse">
          <thead className="sticky top-0 bg-[#10182a] text-[10px] uppercase text-slate-400 border-b border-[#1d2b45]">
            <tr>
              <th className="py-1.5 px-2 w-8">#</th>
              <th className="py-1.5 px-2">Raw 3AC IR</th>
              <th className="py-1.5 px-2 w-20 text-center">Status</th>
              <th className="py-1.5 px-2">Optimized 3AC IR</th>
            </tr>
          </thead>
          <tbody className="divide-y divide-[#141f34]">
            {rows.map((r) => (
              <tr
                key={r.raw_id}
                title={r.reason || ''}
                className={
                  r.status === 'eliminated'
                    ? 'bg-rose-950/20'
                    : r.status === 'folded'
                    ? 'bg-emerald-950/20'
                    : r.status === 'simplified'
                    ? 'bg-sky-950/20'
                    : ''
                }
              >
                <td className="py-1 px-2 text-slate-600">{r.raw_id}</td>
                <td
                  className={`py-1 px-2 ${
                    r.status === 'eliminated'
                      ? 'text-slate-500 line-through'
                      : r.raw_op === 'CONV_UNIT'
                      ? 'text-amber-300'
                      : 'text-slate-300'
                  }`}
                >
                  {r.raw_text}
                </td>
                <td className="py-1 px-2 text-center">
                  <span
                    className={`px-1.5 py-0.5 rounded text-[9px] uppercase border ${badgeFor(
                      r.status
                    )}`}
                  >
                    {r.status}
                  </span>
                </td>
                <td className="py-1 px-2">
                  {r.opt_text ? (
                    <span
                      className={
                        r.status === 'kept' ? 'text-slate-300' : 'text-emerald-300 font-semibold'
                      }
                    >
                      {r.opt_text}
                    </span>
                  ) : (
                    <span className="text-rose-400/80 italic text-[10px]">
                      — {r.reason || 'eliminated'}
                    </span>
                  )}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
}

function AssemblyTab({ assembly = '', asmStats, optimizeEnabled }) {
  const [copied, setCopied] = useState(false);

  if (!assembly) {
    return <div className="p-6 text-center text-xs text-slate-400">No x86-64 assembly emitted.</div>;
  }

  const copyAsm = () => {
    navigator.clipboard?.writeText(assembly);
    setCopied(true);
    setTimeout(() => setCopied(false), 1500);
  };

  const lines = assembly.split('\n');

  const highlightAsm = (line) => {
    const trimmed = line.trim();
    if (!trimmed) return '\u200B';
    if (trimmed.startsWith('#')) return <span className="text-slate-500 italic">{line}</span>;
    if (trimmed.startsWith('.') && trimmed.endsWith(':')) {
      return <span className="text-sky-300 font-semibold">{line}</span>;
    }
    if (trimmed.endsWith(':')) {
      return <span className="text-violet-300 font-bold">{line}</span>;
    }
    if (trimmed.startsWith('.')) {
      return <span className="text-amber-300">{line}</span>;
    }
    const commentIdx = line.indexOf('#');
    const codePart = commentIdx >= 0 ? line.slice(0, commentIdx) : line;
    const commentPart = commentIdx >= 0 ? line.slice(commentIdx) : '';

    const m = codePart.match(/^(\s*)([a-zA-Z0-9_]+)(.*)$/);
    if (!m) return <span className="text-slate-300">{line}</span>;

    const [, indent, op, rest] = m;
    const isSSE = /^(movsd|addsd|subsd|mulsd|divsd|ucomisd|cvtsi2sdq|xorpd)/.test(op);
    return (
      <>
        <span>{indent}</span>
        <span className={isSSE ? 'text-cyan-300 font-semibold' : 'text-emerald-300 font-medium'}>
          {op}
        </span>
        <span className="text-slate-200">{rest}</span>
        {commentPart && <span className="text-slate-500 italic">{commentPart}</span>}
      </>
    );
  };

  return (
    <div className="flex flex-col h-full">
      <div className="flex flex-wrap items-center justify-between gap-2 px-3.5 py-2 bg-[#0a0f1c] border-b border-[#1a253d]">
        <div className="flex flex-wrap items-center gap-2 text-[11px] font-mono">
          <span className="px-2 py-0.5 rounded bg-emerald-500/15 text-emerald-300 border border-emerald-500/30">
            0 B Unit Metadata
          </span>
          <span className="text-slate-300">
            {asmStats?.active_instructions ?? 0} instrs • {asmStats?.active_lines ?? lines.length}{' '}
            lines
          </span>
          <span className="text-slate-500">
            ({optimizeEnabled ? 'Optimized' : 'Unoptimized'})
          </span>
        </div>
        <button
          onClick={copyAsm}
          className="flex items-center gap-1 px-2 py-1 rounded bg-[#11192c] border border-[#1f2d47] text-[11px] text-slate-300 hover:text-cyan-300"
        >
          {copied ? <Check className="w-3.5 h-3.5 text-emerald-400" /> : <Copy className="w-3.5 h-3.5" />}
          {copied ? 'Copied' : 'Copy .s'}
        </button>
      </div>

      <div className="flex-1 overflow-auto p-3 bg-[#090d17] font-mono text-[12px] leading-[19px]">
        {lines.map((line, i) => (
          <div key={i} className="flex hover:bg-[#111a2e]/70 px-1 rounded">
            <span className="w-9 text-right pr-3 text-slate-600 select-none text-[10px] shrink-0">
              {i + 1}
            </span>
            <span className="whitespace-pre">{highlightAsm(line)}</span>
          </div>
        ))}
      </div>
    </div>
  );
}

const TABS = [
  { id: 'tokens', label: 'Tokens', phase: '1', icon: Code2 },
  { id: 'ast', label: 'AST', phase: '2', icon: ListTree },
  { id: 'semantics', label: 'Semantics', phase: '3', icon: Scale },
  { id: 'raw_ir', label: 'Raw IR', phase: '4', icon: Layers },
  { id: 'opt_ir', label: 'Optimized IR', phase: '5', icon: Sparkles },
  { id: 'asm', label: 'x86-64 ASM', phase: '6', icon: Cpu },
];

export default function CompilerXRay({ result, optimizeEnabled, activeTab, onTabChange }) {
  const badgeCount = (id) => {
    if (!result) return null;
    if (id === 'tokens') return result.tokens?.length ?? 0;
    if (id === 'semantics') return result.semantics?.symbols?.length ?? 0;
    if (id === 'raw_ir') return result.raw_ir?.length ?? 0;
    if (id === 'opt_ir') return result.optimized_ir?.length ?? 0;
    if (id === 'asm') return result.assembly_stats?.active_lines ?? 0;
    return null;
  };

  return (
    <div className="flex flex-col h-full bg-[#0c1220] border border-[#1d2b45] rounded-xl overflow-hidden">
      {/* Header */}
      <div className="flex items-center justify-between px-3.5 py-2 bg-[#10182a] border-b border-[#1d2b45]">
        <div className="flex items-center gap-2">
          <GitBranch className="w-4 h-4 text-violet-400" />
          <span className="text-xs font-semibold text-slate-100">
            Compiler X-Ray — 6-Phase CS424 Pipeline
          </span>
        </div>
        {result?.timings?.total_ms !== undefined && (
          <span className="text-[10px] font-mono text-slate-400">
            unic pipeline: {result.timings.total_ms.toFixed(2)} ms
          </span>
        )}
      </div>

      {/* 6-Phase Tab Bar */}
      <div className="flex items-center overflow-x-auto bg-[#0a0f1c] border-b border-[#1d2b45] px-1.5 pt-1.5 gap-0.5">
        {TABS.map((t) => {
          const Icon = t.icon;
          const active = activeTab === t.id;
          const count = badgeCount(t.id);
          return (
            <button
              key={t.id}
              onClick={() => onTabChange(t.id)}
              className={`flex items-center gap-1 px-2 py-1.5 rounded-t-lg text-[11px] font-medium whitespace-nowrap transition border-b-2 ${
                active
                  ? 'bg-[#121c31] text-cyan-200 border-cyan-400'
                  : 'text-slate-400 border-transparent hover:text-slate-200 hover:bg-[#10182a]'
              }`}
            >
              <span className="text-[9px] font-mono px-1 rounded bg-slate-800 text-slate-400">
                P{t.phase}
              </span>
              <Icon className="w-3 h-3 shrink-0" />
              <span>{t.label}</span>
              {count !== null && count > 0 && (
                <span className="text-[10px] font-mono text-slate-500">({count})</span>
              )}
            </button>
          );
        })}
      </div>

      {/* Tab Content */}
      <div className="flex-1 overflow-hidden">
        {activeTab === 'tokens' && <TokensTab tokens={result?.tokens} />}
        {activeTab === 'ast' && <ASTTab ast={result?.ast} />}
        {activeTab === 'semantics' && <SemanticsTab semantics={result?.semantics} />}
        {activeTab === 'raw_ir' && <RawIRTab rawIr={result?.raw_ir} />}
        {activeTab === 'opt_ir' && (
          <OptimizedIRTab diff={result?.ir_diff} metrics={result?.optimization_metrics} />
        )}
        {activeTab === 'asm' && (
          <AssemblyTab
            assembly={result?.assembly}
            asmStats={result?.assembly_stats}
            optimizeEnabled={optimizeEnabled}
          />
        )}
      </div>
    </div>
  );
}
