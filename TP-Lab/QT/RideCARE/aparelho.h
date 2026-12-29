#pragma once
#include <QJsonObject>
#include <QLabel>
#include <QList>
#include <QNetworkAccessManager>
#include <QSerialPort>
#include <QTimer>
#include <QUdpSocket>
#include <QWidget>

class Aparelho : public QWidget
{
    Q_OBJECT
public:
    explicit Aparelho(QWidget *parent = nullptr);

private:
    enum Menu { Ocupantes, Avisos, Emergencia, Aceleracao, TotalMenus };

    void premido();
    void largado();
    void desenhar();
    void ligarPlaca();
    void lerPlaca();
    void novaAmostra(int x, int y, int z);
    void publicarEstado();
    void registarEmergencia();
    void lerAvisos();
    void enviar(const QByteArray &metodo, const QString &caminho, const QJsonObject &dados);
    QPixmap imagemQr(const QString &texto) const;

    QLabel *ecra;
    QLabel *estadoPlaca;
    QSerialPort porta;       // ligação à STM32
    QTimer timerLigacao;     // procura a placa
    QNetworkAccessManager rede;
    QByteArray bufferSerie;  // texto recebido da placa, linha a linha
    QLabel *textoAcel;
    QList<int> amostrasX, magnitudes;   // últimos 2 s de leituras
    int baseX = 0;
    bool baseFeita = false;
    bool emMovimento = false;
    double lat = 41.5454, lon = -8.4265;   // GPS simulado (Braga)
    QTimer timerGps;
    QLabel *textoGps;
    QUdpSocket udp;          // recebe a contagem do programa de PIVC
    QTimer timerAvisos;      // pergunta à Firebase se há avisos novos
    QLabel *estadoFirebase;
    QString ultimoAviso;     // id + texto do último aviso mostrado
    QTimer timer;            // mede o toque longo
    int menu = Ocupantes;
    bool mostraQr = false;

    // Dados do aparelho (mais tarde vão para a Firebase)
    int ocupantes = 0;
    QString aviso = "Sem avisos";
    bool emergencia = false;
    QString aceleracao = "CONSTANTE";
};
