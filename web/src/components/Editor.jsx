import React, { useMemo, useRef } from 'react';
import { AlertTriangle, FileCode2 } from 'lucide-react';

const KEYWORDS = new Set([
  'struct',
  'func',
  'let',
  'if',
  'else',
  'while',
  'for',
  'return',
]);
const TYPES = new Set(['void', 'int', 'bool', 'float']);
const BUILTINS = new Set(['print', 'emit_point', 'sqrt', 'sin', 'cos', 'abs']);
const BOOLS = new Set(['true', 'false']);

function highlightLine(line) {
  const parts = [];
  let i = 0;
  const len = line.length;

  const push = (text, cls) => {
    parts.push(
      <span key={parts.length} className={cls}>
        {text}
      </span>
    );
  };

  while (i < len) {
    // Line comment
    if (line[i] === '/' && line[i + 1] === '/') {
      push(line.slice(i), 'text-slate-500 italic');
      break;
    }

    // Float or int literal possibly followed immediately by <unit>
    if (/[0-9]/.test(line[i])) {
      const m = line.slice(i).match(/^[0-9]+(\.[0-9]+)?([eE][+-]?[0-9]+)?/);
      if (m) {
        push(m[0], 'text-emerald-300');
        i += m[0].length;
        // Immediate unit suffix <...>
        if (line[i] === '<') {
          const um = line.slice(i).match(/^<[a-zA-Z1(][a-zA-Z0-9*/^()\- \t]*>/);
          if (um) {
            push(um[0], 'text-amber-300 bg-amber-500/10 rounded px-0.5');
            i += um[0].length;
          }
        }
        continue;
      }
    }

    // Identifiers, keywords, types, and float<unit>
    if (/[a-zA-Z_]/.test(line[i])) {
      const m = line.slice(i).match(/^[a-zA-Z_][a-zA-Z0-9_]*/);
      if (m) {
        const word = m[0];
        if (KEYWORDS.has(word)) {
          push(word, 'text-violet-400 font-medium');
        } else if (TYPES.has(word)) {
          push(word, 'text-cyan-300 font-medium');
        } else if (BUILTINS.has(word)) {
          push(word, 'text-sky-300');
        } else if (BOOLS.has(word)) {
          push(word, 'text-rose-300');
        } else if (/^[A-Z]/.test(word)) {
          push(word, 'text-teal-300');
        } else {
          push(word, 'text-slate-200');
        }
        i += word.length;

        // float<unit>
        if (word === 'float') {
          const ws = line.slice(i).match(/^[ \t]*/)[0];
          const rest = line.slice(i + ws.length);
          if (rest[0] === '<') {
            const um = rest.match(/^<[a-zA-Z1(][a-zA-Z0-9*/^()\- \t]*>/);
            if (um) {
              if (ws) push(ws, '');
              push(um[0], 'text-amber-300 bg-amber-500/10 rounded px-0.5');
              i += ws.length + um[0].length;
            }
          }
        }
        continue;
      }
    }

    // Operators & punctuation
    if (/[+\-*/%=<>!&|.,;(){}[\]]/.test(line[i])) {
      push(line[i], 'text-slate-400');
      i++;
      continue;
    }

    push(line[i], 'text-slate-200');
    i++;
  }

  return parts.length > 0 ? parts : '\u200B';
}

export default function Editor({ code, onChange, errors = [], onRun, activeScenarioTitle }) {
  const textareaRef = useRef(null);
  const preRef = useRef(null);
  const gutterRef = useRef(null);

  const lines = useMemo(() => code.split('\n'), [code]);

  const errorsByLine = useMemo(() => {
    const map = new Map();
    for (const err of errors) {
      if (!map.has(err.line)) map.set(err.line, []);
      map.get(err.line).push(err);
    }
    return map;
  }, [errors]);

  const syncScroll = () => {
    if (!textareaRef.current) return;
    const { scrollTop, scrollLeft } = textareaRef.current;
    if (preRef.current) {
      preRef.current.scrollTop = scrollTop;
      preRef.current.scrollLeft = scrollLeft;
    }
    if (gutterRef.current) {
      gutterRef.current.scrollTop = scrollTop;
    }
  };

  const handleKeyDown = (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key === 'Enter') {
      e.preventDefault();
      onRun?.();
      return;
    }
    if (e.key === 'Tab') {
      e.preventDefault();
      const el = textareaRef.current;
      const start = el.selectionStart;
      const end = el.selectionEnd;
      const next = code.slice(0, start) + '    ' + code.slice(end);
      onChange(next);
      requestAnimationFrame(() => {
        el.selectionStart = el.selectionEnd = start + 4;
      });
    }
  };

  return (
    <div className="flex flex-col h-full bg-[#0c1220] border border-[#1d2b45] rounded-xl overflow-hidden">
      {/* Editor Header */}
      <div className="flex items-center justify-between px-3.5 py-2 bg-[#10182a] border-b border-[#1d2b45]">
        <div className="flex items-center gap-2 min-w-0">
          <FileCode2 className="w-4 h-4 text-cyan-400 shrink-0" />
          <span className="text-xs font-semibold text-slate-200 truncate">
            {activeScenarioTitle || 'main.uni'}
          </span>
          <span className="text-[10px] font-mono px-1.5 py-0.5 rounded bg-cyan-500/10 text-cyan-300 border border-cyan-500/20">
            UniLang
          </span>
        </div>
        <div className="flex items-center gap-3 text-[11px] text-slate-400">
          <span>{lines.length} lines</span>
          <span className="hidden sm:inline text-slate-500">Ctrl+Enter to Run</span>
        </div>
      </div>

      {/* Editor Body */}
      <div className="relative flex-1 flex overflow-hidden min-h-[220px]">
        {/* Line Numbers Gutter */}
        <div
          ref={gutterRef}
          className="w-12 py-3 bg-[#0a0f1c] border-r border-[#1a253d] overflow-hidden select-none text-right pr-2.5 font-mono text-[12px] leading-[21px] text-slate-500 shrink-0"
        >
          {lines.map((_, idx) => {
            const lineNum = idx + 1;
            const hasErr = errorsByLine.has(lineNum);
            return (
              <div
                key={lineNum}
                className={`relative h-[21px] flex items-center justify-end gap-1 ${
                  hasErr ? 'text-rose-400 font-semibold' : ''
                }`}
              >
                {hasErr && (
                  <span
                    className="w-1.5 h-1.5 rounded-full bg-rose-500 shadow-[0_0_6px_#f43f5e]"
                    title={errorsByLine.get(lineNum)[0].message}
                  />
                )}
                <span>{lineNum}</span>
              </div>
            );
          })}
        </div>

        {/* Code Highlight Layer + Transparent Editable Textarea */}
        <div className="relative flex-1 overflow-hidden">
          <pre
            ref={preRef}
            aria-hidden="true"
            className="editor-code-layer absolute inset-0 m-0 py-3 px-3.5 overflow-hidden pointer-events-none"
          >
            {lines.map((line, idx) => {
              const lineNum = idx + 1;
              const lineErrs = errorsByLine.get(lineNum);
              return (
                <div
                  key={lineNum}
                  className={`h-[21px] ${
                    lineErrs
                      ? 'bg-rose-500/15 -mx-3.5 px-3.5 border-l-2 border-rose-500'
                      : ''
                  }`}
                >
                  <span className={lineErrs ? 'error-squiggle' : ''}>
                    {highlightLine(line)}
                  </span>
                </div>
              );
            })}
          </pre>

          <textarea
            ref={textareaRef}
            value={code}
            onChange={(e) => onChange(e.target.value)}
            onScroll={syncScroll}
            onKeyDown={handleKeyDown}
            spellCheck={false}
            autoCapitalize="off"
            autoComplete="off"
            autoCorrect="off"
            className="editor-code-layer absolute inset-0 w-full h-full m-0 py-3 px-3.5 bg-transparent text-transparent caret-cyan-400 resize-none outline-none overflow-auto"
          />
        </div>
      </div>

      {/* Inline Error Footer */}
      {errors.length > 0 && (
        <div className="max-h-24 overflow-y-auto bg-rose-950/40 border-t border-rose-500/30 px-3.5 py-2 space-y-1">
          {errors.map((err, i) => (
            <div key={i} className="flex items-start gap-2 text-xs">
              <AlertTriangle className="w-3.5 h-3.5 text-rose-400 shrink-0 mt-0.5" />
              <div className="font-mono text-[11px] leading-snug">
                <span className="text-rose-300 font-semibold">
                  [{err.stage}] L{err.line}:C{err.col}
                </span>{' '}
                <span className="text-rose-100">{err.message}</span>
              </div>
            </div>
          ))}
        </div>
      )}
    </div>
  );
}
