# Copia tutto l'output della compilazione PlatformIO anche in build_log.txt
# (nella cartella del progetto), cosi' gli errori si possono leggere/cercare
# senza scorrere il terminale di VS Code.
Import("env")
import os, sys

_log_path = os.path.join(env.subst("$PROJECT_DIR"), "build_log.txt")
_log = open(_log_path, "w", encoding="utf-8", errors="replace")

class _Tee(object):
    def __init__(self, stream):
        self._s = stream
    def write(self, data):
        try:
            _log.write(data); _log.flush()
        except Exception:
            pass
        return self._s.write(data)
    def flush(self):
        try:
            _log.flush()
        except Exception:
            pass
        return self._s.flush()
    def __getattr__(self, name):
        return getattr(self._s, name)

sys.stdout = _Tee(sys.stdout)
sys.stderr = _Tee(sys.stderr)

# Anche l'output dei comandi lanciati da SCons (compilatore: errori/warning)
# passa da qui, altrimenti finirebbe solo nel terminale.
import subprocess

def _tee_spawn(sh, escape, cmd, args, environ):
    line = " ".join(args)
    try:
        p = subprocess.Popen(line, env=environ, shell=False,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        out, _ = p.communicate()
        txt = out.decode("utf-8", errors="replace") if out else ""
        if txt:
            sys.stdout.write(txt)
        return p.returncode
    except Exception as e:
        sys.stdout.write("[log_tee] spawn fallito: %s\n" % e)
        return 1

env.Replace(SPAWN=_tee_spawn)
