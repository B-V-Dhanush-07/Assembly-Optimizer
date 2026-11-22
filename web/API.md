# asmopt web API (served by web/server.py, Python 3 stdlib only)

Run: `make web` (or `python3 web/server.py --port 8080`), open http://localhost:8080
Static files: web/static/ (index.html, app.css, app.js, ...). Everything else is under /api.

## GET /api/info
{ "passes":   [{"key":"unreach","title":"Remove unreachable code","desc":"..."} ...],   // order of a round; includes "schedx" (not in all)
  "cpus":     [{"key":"fwd","name":"5-stage pipeline with forwarding","desc":"..."}, {"key":"nofwd",...}],
  "vms":      [{"key":"single-cycle","label":"Single-cycle"}, {"key":"fwd","label":"5-stage with forwarding"}, {"key":"nofwd","label":"5-stage without forwarding"}],
  "kites":    {"found": true, "path": "/.../kites-cli"},
  "examples": ["workflow.s", "input/xyz.s", ...] }

## GET /api/example?name=workflow.s
{ "name": "...", "source": "..." }

## POST /api/optimize     (JSON body)
{ "source": "<asm text>", "passes": ["cpf","dce"] | "all", "cpu": "fwd"|"nofwd",
  "clock": 100, "loopIters": 10,
  "check": "none" | "final" | "each",          // Kites equivalence: off / once at the end / after every pass
  "vm": "single-cycle"|"fwd"|"nofwd", "regs": "ret"|"all"|"a0,a1,s0", "timeout": 10 }
-> { "ok": true, "error": "", "exitCode": 0,
     "input": "<asm>", "output": "<optimized asm>",
     "log": "<optimizer stdout: '=== Round n ===' lines, '[Pass] ...' change lines, like the GUI log>",
     "cycles": { "before": Estimate, "after": Estimate, "speedup": 2.37 },
     "equivalence": null | Report,               // check == "final" (also filled by "each" with the failing step's report)
     "steps": null | [ {"round":1,"pass":"cpf","equivalent":true,"summary":"..."} ],   // check == "each"
     "failedPass": "" | "dce",                   // check == "each" and a pass broke equivalence
     "failedCode": "" | "<code right after the bad pass>" }
Estimate = { "ok", "error", "processor", "loopIterations", "clockMHz", "staticInstructions", "nops", "loops",
             "knownTripCounts", "executed", "stallCycles", "branchPenalty", "fill", "cycles", "cpi", "microseconds",
             "blocks": [ {"id","name","instructions","stalls","runs","loopDepth","cycles"} ] }
Report = { "ran": bool, "equivalent": bool, "summary": "one line", "differences": [str], "notes": [str],
           "compared": ["a0 (x10)", ...], "vm": "rvss",
           "original":  {"ok","error","output","registers":{"x1":"0x..",...}},
           "optimized": {"ok","error","output","registers":{...}} }
Exit codes of the CLI (exitCode): 0 ok/equivalent, 1 optimizer error, 2 not equivalent / Kites could not run.
On a bad request: HTTP 400 {"ok":false,"error":"..."}.

## POST /api/kites/run   (run one program on Kites, no optimizing)
{ "source": "...", "vm": "single-cycle"|"fwd"|"nofwd", "timeout": 10 }
-> { "ok": bool, "error": "", "vm": "rvss", "output": "<program output lines>",
     "registers": {"x0":"0x...", ... "x31":"0x..."} }
