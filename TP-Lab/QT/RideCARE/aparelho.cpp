#include "aparelho.h"
#include "qrcodegen.hpp"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QLineEdit>
#include <QPushButton>
#include <QSerialPortInfo>
#include <QSpinBox>
#include <QVBoxLayout>

static const QString FIREBASE =
    "https://ridecare-ccfd7-default-rtdb.europe-west1.firebasedatabase.app/";
static const QString VIATURA = "V01";

Aparelho::Aparelho(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("RideCARE - V01");

    // Ecrã pequeno retangular
    ecra = new QLabel;
    ecra->setFixedSize(320, 170);
    ecra->setAlignment(Qt::AlignCenter);
    ecra->setWordWrap(true);
    ecra->setTextFormat(Qt::PlainText);
    ecra->setStyleSheet("background:black; color:#4ef08a; font:bold 20px 'Consolas';");

    // Botão do aparelho: premir 2 segundos mostra o QR
    auto *botao = new QPushButton("BOTÃO");
    timer.setSingleShot(true);
    timer.setInterval(2000);
    connect(botao, &QPushButton::pressed, this, &Aparelho::premido);
    connect(botao, &QPushButton::released, this, &Aparelho::largado);
    connect(&timer, &QTimer::timeout, this, [this] {
        mostraQr = true;
        desenhar();
    });

    // Controlos que simulam os sensores e o admin
    auto *spinOcupantes = new QSpinBox;
    spinOcupantes->setRange(0, 30);
    connect(spinOcupantes, &QSpinBox::valueChanged, this, [this](int v) {
        ocupantes = v;
        desenhar();
        publicarEstado();
    });

    // PIVC: o programa em Python envia o número de ocupantes para a porta 5005
    udp.bind(QHostAddress::LocalHost, 5005);
    connect(&udp, &QUdpSocket::readyRead, this, [this, spinOcupantes] {
        while (udp.hasPendingDatagrams()) {
            QByteArray dados(udp.pendingDatagramSize(), 0);
            udp.readDatagram(dados.data(), dados.size());
            bool ok = false;
            const int n = dados.toInt(&ok);
            if (ok)
                spinOcupantes->setValue(n);   // atualiza o ecrã e a Firebase
        }
    });

    auto *spinAcel = new QDoubleSpinBox;
    spinAcel->setRange(-5, 5);
    spinAcel->setSingleStep(0.5);
    connect(spinAcel, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        aceleracaoValor = v;
        aceleracao = v > 0.5 ? "POSITIVA" : v < -0.5 ? "NEGATIVA" : "CONSTANTE";
        desenhar();
        publicarEstado();
        // histórico para os gráficos da app
        enviar("POST", "aceleracaoHistorico/" + VIATURA,
               {{"valor", v},
                {"timestamp", QJsonObject{{".sv", "timestamp"}}}});
    });

    auto *editAviso = new QLineEdit;
    editAviso->setPlaceholderText("Escrever aviso e premir Enter");
    connect(editAviso, &QLineEdit::returnPressed, this, [this, editAviso] {
        aviso = editAviso->text();
        menu = Avisos;
        mostraQr = false;
        desenhar();
    });

    auto *botaoSos = new QPushButton("Ligar / desligar emergência");
    botaoSos->setAutoDefault(false);
    connect(botaoSos, &QPushButton::clicked, this, [this] {
        emergencia = !emergencia;
        menu = Emergencia;
        mostraQr = false;
        desenhar();
        publicarEstado();
        if (emergencia)
            registarEmergencia();
    });

    auto *simulacao = new QFormLayout;
    simulacao->addRow("Ocupantes", spinOcupantes);
    simulacao->addRow("Aceleração (m/s²)", spinAcel);
    simulacao->addRow("Aviso do admin", editAviso);
    simulacao->addRow(botaoSos);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(ecra, 0, Qt::AlignCenter);
    layout->addWidget(botao);
    botao->hide();    // o botão é o da placa STM32
    layout->addWidget(new QLabel("--- Simulação ---"), 0, Qt::AlignCenter);
    layout->addLayout(simulacao);

    // Placa STM32: ler o botão e voltar a procurar a placa se for desligada
    estadoPlaca = new QLabel("Placa: não ligada");
    layout->addWidget(estadoPlaca);
    connect(&porta, &QSerialPort::readyRead, this, &Aparelho::lerPlaca);
    connect(&porta, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
        if (e == QSerialPort::ResourceError) {     // cabo desligado
            porta.close();
            timer.stop();
            estadoPlaca->setText("Placa: não ligada");
        }
    });
    connect(&timerLigacao, &QTimer::timeout, this, &Aparelho::ligarPlaca);
    timerLigacao.start(2000);
    ligarPlaca();

    // Firebase
    estadoFirebase = new QLabel("Firebase: a ligar...");
    estadoFirebase->setWordWrap(true);
    layout->addWidget(estadoFirebase);
    connect(&timerAvisos, &QTimer::timeout, this, &Aparelho::lerAvisos);
    timerAvisos.start(2000);
    publicarEstado();

    desenhar();
}

void Aparelho::ligarPlaca()
{
    if (porta.isOpen())
        return;

    QString vistas;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        vistas += QString("\n%1 (%2:%3)")
                      .arg(info.portName())
                      .arg(info.vendorIdentifier(), 4, 16, QChar('0'))
                      .arg(info.productIdentifier(), 4, 16, QChar('0'));
        if (info.vendorIdentifier() != 0x0483)     // 0483 = STMicroelectronics
            continue;
        porta.setPort(info);
        porta.setBaudRate(115200);
        if (porta.open(QIODevice::ReadWrite)) {
            porta.setDataTerminalReady(true);
            estadoPlaca->setText("Placa: ligada em " + info.portName());
            return;
        }
        estadoPlaca->setText("Não abre " + info.portName() + ": " + porta.errorString());
        porta.clearError();
        return;
    }
    estadoPlaca->setText("Placa não encontrada. Portas:" + (vistas.isEmpty() ? " nenhuma" : vistas));
}

void Aparelho::lerPlaca()
{
    for (char c : porta.readAll()) {
        if (c == 'P')
            premido();
        else if (c == 'R')
            largado();
    }
}

void Aparelho::premido()
{
    timer.start();
}

void Aparelho::largado()
{
    if (!timer.isActive())      // já foi tratado como toque longo
        return;
    timer.stop();
    if (mostraQr)
        mostraQr = false;       // volta ao menu onde estava
    else
        menu = (menu + 1) % TotalMenus;
    desenhar();
}

void Aparelho::desenhar()
{
    if (mostraQr) {
        ecra->setPixmap(imagemQr("ridecare://viatura/V01"));
        return;
    }
    switch (menu) {
    case Ocupantes:
        ecra->setText(QString("OCUPANTES\n\n%1").arg(ocupantes));
        break;
    case Avisos:
        ecra->setText("AVISOS\n\n" + aviso);
        break;
    case Emergencia:
        ecra->setText(QString("EMERGÊNCIA\n\n") + (emergencia ? "SOS ACIONADO" : "Não acionada"));
        break;
    case Aceleracao:
        ecra->setText("ACELERAÇÃO\n\n" + aceleracao);
        break;
    }
}

QPixmap Aparelho::imagemQr(const QString &texto) const
{
    using qrcodegen::QrCode;
    const QrCode qr = QrCode::encodeText(texto.toUtf8().constData(), QrCode::Ecc::MEDIUM);
    const int margem = 3;
    const int lado = qr.getSize() + 2 * margem;

    QImage img(lado, lado, QImage::Format_RGB32);
    for (int y = 0; y < lado; ++y)
        for (int x = 0; x < lado; ++x)
            img.setPixelColor(x, y, qr.getModule(x - margem, y - margem) ? Qt::black : Qt::white);

    return QPixmap::fromImage(img).scaled(160, 160, Qt::KeepAspectRatio);
}

// ---------- Firebase (API REST) ----------
void Aparelho::enviar(const QByteArray &metodo, const QString &caminho, const QJsonObject &dados)
{
    QNetworkRequest pedido(QUrl(FIREBASE + caminho + ".json"));
    pedido.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    pedido.setTransferTimeout(5000);
    QNetworkReply *resposta = rede.sendCustomRequest(pedido, metodo, QJsonDocument(dados).toJson());
    connect(resposta, &QNetworkReply::finished, this, [this, resposta] {
        estadoFirebase->setText(resposta->error() == QNetworkReply::NoError
                                    ? "Firebase: ligada"
                                    : "Firebase: " + resposta->errorString());
        resposta->deleteLater();
    });
}

void Aparelho::publicarEstado()
{
    // PATCH (e não PUT) para não apagar lat/lng nem outros campos de estado/<viatura>
    enviar("PATCH", "estado/" + VIATURA,
           {{"ocupantes", ocupantes},
            {"aceleracao", aceleracaoValor},
            {"tendencia", aceleracao},
            {"emergencia", emergencia},
            {"timestamp", QJsonObject{{".sv", "timestamp"}}}});
}

void Aparelho::registarEmergencia()
{
    enviar("POST", "emergencias/" + VIATURA,
           {{"timestamp", QJsonObject{{".sv", "timestamp"}}}});
}

void Aparelho::lerAvisos()
{
    QNetworkRequest pedido(QUrl(FIREBASE + "avisos/" + VIATURA + ".json"));
    pedido.setTransferTimeout(5000);
    QNetworkReply *resposta = rede.get(pedido);
    connect(resposta, &QNetworkReply::finished, this, [this, resposta] {
        resposta->deleteLater();
        if (resposta->error() != QNetworkReply::NoError) {
            estadoFirebase->setText("Firebase: " + resposta->errorString());
            return;
        }
        estadoFirebase->setText("Firebase: ligada");

        const QJsonObject avisos = QJsonDocument::fromJson(resposta->readAll()).object();
        if (avisos.isEmpty())
            return;
        // as chaves vêm ordenadas: a última é o aviso mais recente
        const QString id = avisos.keys().last();
        const QJsonValue v = avisos.value(id);
        const QString texto = v.isObject() ? v.toObject().value("texto").toString() : v.toString();
        if (texto.isEmpty() || id + texto == ultimoAviso)
            return;
        ultimoAviso = id + texto;
        aviso = texto;
        menu = Avisos;
        mostraQr = false;
        desenhar();
    });
}
