const express = require('express');
const cors = require('cors');
const fs = require('fs');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { execFile } = require('child_process');

const app = express();
app.use(cors());
app.use(express.json({ limit: '1mb' }));

const ROOT_DIR = path.resolve(__dirname, '..');
const EXAMPLES_DIR = path.join(ROOT_DIR, 'examples');
const RUNTIME_C = path.join(ROOT_DIR, 'compiler', 'runtime', 'runtime.c');
const isWin = process.platform === 'win32';
const UNIC_BIN = path.join(ROOT_DIR, 'compiler', 'build', isWin ? 'unic.exe' : 'unic');

function runProcess(cmd, args, opts = {}) {
  return new Promise((resolve) => {
    const start = process.hrtime.bigint();
    execFile(
      cmd,
      args,
      { timeout: opts.timeout || 5000, maxBuffer: 16 * 1024 * 1024, windowsHide: true },
      (err, stdout, stderr) => {
        const end = process.hrtime.bigint();
        const elapsedMs = Number(end - start) / 1e6;
        let exitCode = 0;
        if (err) {
          exitCode = typeof err.code === 'number' ? err.code : 1;
        }
        resolve({
          exitCode,
          killed: !!(err && err.killed),
          stdout: stdout || '',
          stderr: stderr || '',
          elapsedMs,
          errorMessage: err ? err.message : null,
        });
      }
    );
  });
}

const SCENARIO_META = [
  {
    id: 'mars_orbiter_fixed',
    file: 'mars_orbiter_fixed.uni',
    title: 'Mars Climate Orbiter (Fixed)',
    shortTitle: 'Mars Orbiter',
    domain: 'Aerospace',
    badge: 'UNIT-SAFE',
    description:
      'Auto-converts 150 km -> m and 22 lbf -> N, eliminates round-trip km->m->km conversion, and simulates a 20-step orbital descent.',
  },
  {
    id: 'mars_orbiter_bug',
    file: 'mars_orbiter_bug.uni',
    title: 'Mars Climate Orbiter (1999 Bug)',
    shortTitle: '1999 Bug Demo',
    domain: 'Safety Check',
    badge: 'ERROR CATCH',
    description:
      'Reproduces the $125M NASA unit/dimension failure. UniLang halts compilation with exact [L, M, T] dimensional diagnostics.',
  },
  {
    id: 'projectile_sim',
    file: 'projectile_sim.uni',
    title: 'Projectile & Rocket Trajectory',
    shortTitle: 'Rocket Sim',
    domain: 'Physics',
    badge: 'MIXED UNITS',
    description:
      'Combines km/hr, ft, min, m/s^2, dimensional sqrt(m^2/s^2)->m/s, and folds redundant altitude conversions.',
  },
  {
    id: 'drug_dosage',
    file: 'drug_dosage.uni',
    title: 'Clinical IV Drug-Dosage Calculator',
    shortTitle: 'IV Dosage',
    domain: 'Medical',
    badge: 'CLINICAL SAFE',
    description:
      'Computes infusion pump rate from lb weight, mg/kg/hr order, and mg/mL bag -> mL/hr, tracking 12-hour safe delivery.',
  },
];

app.get('/api/health', async (_req, res) => {
  const compilerExists = fs.existsSync(UNIC_BIN);
  const runtimeExists = fs.existsSync(RUNTIME_C);
  const gccCheck = await runProcess('gcc', ['--version'], { timeout: 3000 });
  res.json({
    ok: compilerExists && runtimeExists && gccCheck.exitCode === 0,
    compiler_path: UNIC_BIN,
    compiler_ready: compilerExists,
    runtime_ready: runtimeExists,
    gcc_ready: gccCheck.exitCode === 0,
    gcc_version: gccCheck.stdout.split('\n')[0]?.trim() || '',
    platform: process.platform,
  });
});

app.get('/api/examples', (_req, res) => {
  const scenarios = SCENARIO_META.map((meta) => {
    const fullPath = path.join(EXAMPLES_DIR, meta.file);
    let code = '';
    try {
      code = fs.readFileSync(fullPath, 'utf8');
    } catch (_e) {
      code = '// Example file not found\n';
    }
    return { ...meta, code };
  });
  res.json({ scenarios });
});

app.post('/api/compile', async (req, res) => {
  const { code = '', optimize = true, run = true } = req.body || {};

  if (typeof code !== 'string') {
    return res.status(400).json({ error: 'Request body must include string field "code".' });
  }

  if (!fs.existsSync(UNIC_BIN)) {
    return res.status(500).json({ error: `UniLang compiler binary not found at ${UNIC_BIN}` });
  }

  const jobId = crypto.randomBytes(6).toString('hex');
  const tmpDir = path.join(os.tmpdir(), `unilang-${jobId}`);
  const srcPath = path.join(tmpDir, 'program.uni');
  const asmPath = path.join(tmpDir, 'program.s');
  const exePath = path.join(tmpDir, isWin ? 'program.exe' : 'program');

  try {
    fs.mkdirSync(tmpDir, { recursive: true });
    fs.writeFileSync(srcPath, code, 'utf8');

    const unicArgs = [srcPath, '--dump-json', '-o', asmPath];
    if (!optimize) unicArgs.push('--no-opt');

    const compProc = await runProcess(UNIC_BIN, unicArgs, { timeout: 5000 });

    let compilerResult;
    try {
      compilerResult = JSON.parse(compProc.stdout);
    } catch (parseErr) {
      return res.status(500).json({
        success: false,
        error: 'Failed to parse compiler JSON output',
        stderr: compProc.stderr,
        stdout: compProc.stdout.slice(0, 1000),
      });
    }

    let execution = {
      ran: false,
      exit_code: null,
      exec_time_ms: 0,
      link_time_ms: 0,
      prints: [],
      points: [],
      channels: compilerResult.semantics?.emit_channels || [],
      stderr: '',
    };

    if (compilerResult.success && run && fs.existsSync(asmPath)) {
      const linkProc = await runProcess(
        'gcc',
        [asmPath, RUNTIME_C, '-O0', '-lm', '-o', exePath],
        { timeout: 10000 }
      );
      execution.link_time_ms = Number(linkProc.elapsedMs.toFixed(2));

      if (linkProc.exitCode !== 0) {
        execution.stderr = `Assembler/Linker failed:\n${linkProc.stderr}`;
        execution.exit_code = linkProc.exitCode;
      } else {
        const runProc = await runProcess(exePath, [], { timeout: 3000 });
        execution.ran = true;
        execution.exit_code = runProc.exitCode;
        execution.exec_time_ms = Number(runProc.elapsedMs.toFixed(3));
        execution.stderr = runProc.killed
          ? 'Execution timed out (3s safety limit exceeded)'
          : runProc.stderr;

        const lines = runProc.stdout.split(/\r?\n/);
        for (const line of lines) {
          if (line.startsWith('[PRINT] ')) {
            execution.prints.push(line.slice(8).trim());
          } else if (line.startsWith('[POINT] ')) {
            try {
              const arr = JSON.parse(line.slice(8).trim());
              if (Array.isArray(arr)) execution.points.push(arr);
            } catch (_ignore) {
              // ignore malformed point line
            }
          }
        }
      }
    }

    return res.json({
      ...compilerResult,
      execution,
    });
  } catch (err) {
    return res.status(500).json({
      success: false,
      error: err.message || 'Internal server error during compilation',
    });
  } finally {
    try {
      fs.rmSync(tmpDir, { recursive: true, force: true });
    } catch (_ignore) {
      // ignore temp cleanup errors on Windows file locks
    }
  }
});

// Serve built frontend static files in production if web/dist exists
const webDist = path.join(ROOT_DIR, 'web', 'dist');
if (fs.existsSync(webDist)) {
  app.use(express.static(webDist));
  app.get('*', (_req, res) => {
    res.sendFile(path.join(webDist, 'index.html'));
  });
}

const PORT = process.env.PORT || 3001;
app.listen(PORT, () => {
  console.log(`UniLang Workbench Server running on http://localhost:${PORT}`);
  console.log(`Compiler binary: ${UNIC_BIN} (${fs.existsSync(UNIC_BIN) ? 'READY' : 'MISSING'})`);
});
