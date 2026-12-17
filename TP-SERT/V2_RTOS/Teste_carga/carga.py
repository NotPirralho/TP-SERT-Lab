"""Teste de carga da V2: envia comandos a uma taxa fixa e conta as respostas.

Uso (feche o Serial Monitor do Arduino antes, so um programa pode usar a COM):
    pip install pyserial
    python carga.py COM3 --taxa 50 --duracao 30

Durante o teste carregue no botao (cliques) e depois escreva STATUS/STACK
no Serial Monitor para ver LOST log/ev/rx e a folga das stacks.
"""
import argparse
import threading
import time

import serial

CMDS = ["LED1 ON", "LED1 OFF", "LED2 ON", "LED2 OFF", "FREQ+", "FREQ-", "BUZ ON", "BUZ OFF", "MODE A", "STOP"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("porta")
    ap.add_argument("--taxa", type=float, default=50.0, help="comandos por segundo")
    ap.add_argument("--duracao", type=float, default=30.0, help="segundos")
    ap.add_argument("--so", default="", help="enviar sempre este comando (ex.: STATUS)")
    args = ap.parse_args()

    ser = serial.Serial(args.porta, 115200, timeout=0.1)
    contagem = {"OK": 0, "ERR": 0, "outras": 0}
    parar = threading.Event()

    def ler():
        while not parar.is_set():
            linha = ser.readline().decode(errors="replace").strip()
            if not linha:
                continue
            if linha == "OK":
                contagem["OK"] += 1
            elif linha.startswith("ERR"):
                contagem["ERR"] += 1
            else:
                contagem["outras"] += 1       # linhas de log e de STATUS

    t = threading.Thread(target=ler, daemon=True)
    t.start()

    periodo = 1.0 / args.taxa
    inicio = time.perf_counter()
    enviados = 0
    while time.perf_counter() - inicio < args.duracao:
        cmd = args.so or CMDS[enviados % len(CMDS)]
        ser.write((cmd + "\n").encode())
        enviados += 1
        alvo = inicio + enviados * periodo        # tempo absoluto: sem deriva
        resto = alvo - time.perf_counter()
        if resto > 0:
            time.sleep(resto)

    time.sleep(1.0)
    parar.set()
    t.join()
    ser.close()
    print(f"enviados={enviados}  OK={contagem['OK']}  ERR={contagem['ERR']}  outras_linhas={contagem['outras']}")
    print(f"respostas em falta (OK+ERR vs enviados): {enviados - contagem['OK'] - contagem['ERR']}")


if __name__ == "__main__":
    main()
