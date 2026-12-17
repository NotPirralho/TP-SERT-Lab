"""RideCARE - PIVC: contar ocupantes (deteção de caras).

Instalar:  pip install "opencv-python<5"
Correr:    python contar_ocupantes.py imagens
           ("imagens" é a pasta com as fotografias)
Teclas:    qualquer tecla passa à imagem seguinte, q sai
"""
import socket
import sys
from pathlib import Path

import cv2

MAXIMO = 30
QT = ("127.0.0.1", 5005)  # onde o programa Qt está à escuta
ligacao = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
detetor = cv2.CascadeClassifier(cv2.data.haarcascades + "haarcascade_frontalface_default.xml")


def detetar(imagem):
    cinzento = cv2.cvtColor(imagem, cv2.COLOR_BGR2GRAY)
    cinzento = cv2.equalizeHist(cinzento)  # ajuda com pouca luz
    return detetor.detectMultiScale(cinzento, scaleFactor=1.1, minNeighbors=6, minSize=(60, 60))


def desenhar(imagem, caras, total):
    for (x, y, l, a) in caras:
        cv2.rectangle(imagem, (x, y), (x + l, y + a), (0, 255, 0), 2)
    cv2.putText(imagem, f"Ocupantes: {total}", (10, 35),
                cv2.FONT_HERSHEY_SIMPLEX, 1, (0, 255, 0), 2)
    cv2.imshow("RideCARE - PIVC", imagem)


def main():
    pasta = Path(sys.argv[1] if len(sys.argv) > 1 else "imagens")
    ficheiros = sorted(f for f in pasta.glob("*") if f.suffix.lower() in (".jpg", ".jpeg", ".png"))
    if not ficheiros:
        sys.exit(f"Não encontrei imagens na pasta '{pasta}'.")

    saida = Path("resultados")
    saida.mkdir(exist_ok=True)
    linhas = ["imagem;detetados"]
    for ficheiro in ficheiros:
        imagem = cv2.imread(str(ficheiro))
        if imagem is None:
            print("Não consegui abrir", ficheiro.name)
            continue
        # todas as imagens ficam com 1000 píxeis de largura
        escala = 1000 / imagem.shape[1]
        imagem = cv2.resize(imagem, None, fx=escala, fy=escala)

        caras = detetar(imagem)
        total = min(len(caras), MAXIMO)
        print(f"{ficheiro.name}: {total} ocupante(s)")
        linhas.append(f"{ficheiro.name};{total}")
        ligacao.sendto(str(total).encode(), QT)  # envia para o Qt
        desenhar(imagem, caras, total)
        cv2.imwrite(str(saida / ficheiro.name), imagem)
        if cv2.waitKey(0) & 0xFF == ord("q"):
            break

    cv2.destroyAllWindows()
    (saida / "contagens.csv").write_text("\n".join(linhas), encoding="utf-8-sig")


if __name__ == "__main__":
    main()