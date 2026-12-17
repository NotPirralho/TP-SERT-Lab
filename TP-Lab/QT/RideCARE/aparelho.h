#pragma once
#include <QJsonObject>
#include <QLabel>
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
    double aceleracaoValor = 0.0;     // valor em m/s², para a Firebase
};
