#!/usr/bin/env python3
"""
Script de PC para testar o protocolo USB CDC do trabalho SETR (V1 e V2).

Requisitos:  pip install pyserial

Utilização:
  python3 pc_test.py --list                         # lista portas série
  python3 pc_test.py -p /dev/tty.usbmodemXXXX term  # terminal interativo
  python3 pc_test.py -p /dev/tty.usbmodemXXXX func  # teste funcional (OK/ERR)
  python3 pc_test.py -p /dev/tty.usbmodemXXXX rest --duration 60
                                                    # cenário de repouso (secção 6)
  python3 pc_test.py -p /dev/tty.usbmodemXXXX load --rate 50 --duration 60
                                                    # cenário de carga (secção 6)

Nos cenários rest/load o script liga o Modo A, faz MEAS RESET, corre o
cenário e no fim pede MEAS e STATUS, gravando o resumo em
results_<cenário>_<data>.txt. Durante o cenário, dar >= 50 cliques simples
no botão (cada um reinicia o Modo A) para a latência botão -> buzzer.

Todas as linhas recebidas são também gravadas em log_<data>.txt, para usar
como evidência no relatório.
"""
import argparse
import datetime
import sys
import threading
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("Falta o pyserial: pip install pyserial")


class Link:
    """Lê a porta numa thread e separa respostas (OK/ERR/STATUS) do log."""

    def __init__(self, port, logfile):
        self.ser = serial.Serial(port, 115200, timeout=0.05)
        self.log = open(logfile, "w", encoding="utf-8")
        self.lock = threading.Lock()
        self.replies = []          # linhas OK / ERR ...
        self.info = []             # linhas MEAS / STATUS
        self.lines = 0
        self.running = True
        self.echo = False
        threading.Thread(target=self._reader, daemon=True).start()

    def _reader(self):
        buf = b""
        while self.running:
            buf += self.ser.read(256)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode(errors="replace").rstrip("\r")
                stamp = time.time()
                self.log.write(f"{stamp:.3f} {line}\n")
                with self.lock:
                    self.lines += 1
                    if line == "OK" or line.startswith("ERR"):
                        self.replies.append((stamp, line))
                    elif line.startswith("MEAS") or line.startswith("STATUS"):
                        self.info.append(line)
                if self.echo:
                    print(line)

    def send(self, cmd):
        self.ser.write((cmd + "\n").encode())

    def wait_reply(self, timeout=1.0):
        t_end = time.time() + timeout
        while time.time() < t_end:
            with self.lock:
                if self.replies:
                    return self.replies.pop(0)[1]
            time.sleep(0.005)
        return None

    def close(self):
        self.running = False
        time.sleep(0.1)
        self.ser.close()
        self.log.close()


def cmd_term(link):
    link.echo = True
    print("Terminal interativo (Ctrl+C para sair). Escreve comandos em maiúsculas.")
    try:
        for line in sys.stdin:
            link.send(line.strip())
    except KeyboardInterrupt:
        pass


FUNC_TESTS = [
    # (comando, resposta esperada no início)
    ("HELP", "OK"),
    ("STATUS", "OK"),
    ("LED1 ON", "OK"), ("LED1 OFF", "OK"), ("LED1 AUTO", "OK"),
    ("LED2 ON", "OK"), ("LED2 AUTO", "OK"),
    ("LED3 ON", "ERR UNKNOWN_CMD"),
    ("LED1 BLINK", "ERR BAD_ARG"),
    ("MODE A", "OK"),
    ("FREQ+", "OK"), ("FREQ-", "OK"),
    ("MODE B", "OK"),
    ("STOP", "OK"),
    ("BUZ OFF", "OK"), ("BUZ ON", "OK"),
    ("THR 1200", "OK"), ("THR 99999", "ERR OUT_OF_RANGE"), ("THR abc", "ERR BAD_NUMBER"),
    ("CO2 800", "OK"),
    ("MODE A", "OK"),
    ("CO2 1300", "OK"),                       # entra em emergência (thr 1200)
    ("STOP", "ERR CO2_ALARM"),                # ignorado durante a emergência
    ("MODE B", "ERR CO2_ALARM"),
    ("BUZ OFF", "ERR CO2_ALARM"),
    ("CO2 1150", "OK"),                       # 1150 ≥ 1100: continua em alarme (histerese)
    ("STOP", "ERR CO2_ALARM"),
    ("CO2 1000", "OK"),                       # < 1100: sai da emergência
    ("STOP", "OK"),
    ("THR 1000", "OK"),
    ("mode a", "ERR UNKNOWN_CMD"),            # só maiúsculas
    ("X" * 80, "ERR LINE_TOO_LONG"),
    ("STATUS", "OK"),
]


def cmd_func(link):
    fails = 0
    for cmd, expected in FUNC_TESTS:
        link.send(cmd)
        got = link.wait_reply()
        ok = got is not None and got.startswith(expected)
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {cmd[:30]:30s} -> {got}  (esperado: {expected})")
        time.sleep(0.05)
    print(f"\n{len(FUNC_TESTS) - fails}/{len(FUNC_TESTS)} testes passaram")
    return fails == 0


def run_scenario(link, name, rate, duration, cycle):
    """Liga o Modo A, faz MEAS RESET, envia <cycle> a <rate> cmd/s durante
    <duration> s e recolhe MEAS + STATUS no fim."""
    for c in ("LED1 AUTO", "LED2 AUTO", "BUZ ON", "MODE A", "MEAS RESET"):
        link.send(c)
        link.wait_reply()
    with link.lock:
        link.replies.clear()
        link.info.clear()

    print(f"Cenário '{name}': {rate} cmd/s durante {duration:.0f} s. "
          "Dá >= 50 cliques simples no botão agora.")
    period = 1.0 / rate
    sent = 0
    t0 = time.perf_counter()
    next_t = t0
    while time.perf_counter() - t0 < duration:
        link.send(cycle[sent % len(cycle)])
        sent += 1
        next_t += period
        delay = next_t - time.perf_counter()
        if delay > 0:
            time.sleep(delay)
    elapsed = time.perf_counter() - t0
    time.sleep(1.0)                           # espera pelas últimas respostas

    with link.lock:
        replies = len(link.replies)
        oks = sum(1 for _, r in link.replies if r == "OK")
        link.replies.clear()
        link.info.clear()

    link.send("MEAS")
    link.wait_reply(2.0)
    link.send("STATUS")
    link.wait_reply(2.0)
    time.sleep(0.2)
    with link.lock:
        info = list(link.info)

    summary = [
        f"Cenario: {name}",
        f"Enviados: {sent} ({sent / elapsed:.1f} cmd/s)  respostas: {replies}  "
        f"OK: {oks}  em falta: {sent - replies}",
        *info,
    ]
    out = f"results_{name}_{datetime.datetime.now():%Y%m%d_%H%M%S}.txt"
    with open(out, "w", encoding="utf-8") as f:
        f.write("\n".join(summary) + "\n")
    print("\n".join(summary))
    print(f"Resumo gravado em {out}")


def cmd_rest(link, duration):
    """Repouso: só o Modo A ativo. Envia LED2 ON/OFF a 2 cmd/s só para ter
    amostras da latência USB -> LED (carga desprezável)."""
    run_scenario(link, "rest", 2.0, duration, ["LED2 ON", "LED2 OFF"])
    link.send("LED2 AUTO")


def cmd_load(link, rate, duration):
    """Carga: Modo A + comandos a <rate>/s (+ cliques no botão)."""
    cycle = ["LED2 ON", "STATUS", "FREQ+", "LED2 OFF", "FREQ-", "LED1 AUTO"]
    run_scenario(link, "load", rate, duration, cycle)
    link.send("LED2 AUTO")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-p", "--port")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("mode", nargs="?", choices=["term", "func", "rest", "load"],
                    default="term")
    ap.add_argument("--rate", type=float, default=50.0)
    ap.add_argument("--duration", type=float, default=30.0)
    a = ap.parse_args()

    if a.list or not a.port:
        for p in serial.tools.list_ports.comports():
            print(p.device, "-", p.description)
        return

    logfile = f"log_{datetime.datetime.now():%Y%m%d_%H%M%S}.txt"
    link = Link(a.port, logfile)
    time.sleep(0.2)
    try:
        if a.mode == "term":
            cmd_term(link)
        elif a.mode == "func":
            cmd_func(link)
        elif a.mode == "rest":
            cmd_rest(link, a.duration)
        else:
            cmd_load(link, a.rate, a.duration)
    finally:
        link.close()
        print(f"Log gravado em {logfile}")


if __name__ == "__main__":
    main()
