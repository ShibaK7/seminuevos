#include "adapters/contract/paymentreceipttemplate.h"

#include "adapters/contract/numbertowordses.h"

#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QIODevice>
#include <QLocale>
#include <QMap>
#include <QPageLayout>
#include <QPrinter>
#include <QRegularExpression>
#include <QStringConverter>
#include <QTextDocument>
#include <QTextStream>
#include <QUrl>

namespace {

const QString kTemplatePath = QStringLiteral(":/templates/payment_receipt_template.html");

QString dateInSpanish(const QDate &date)
{
    if (!date.isValid())
        return QString();
    return QLocale(QLocale::Spanish, QLocale::Mexico)
        .toString(date, QStringLiteral("d 'de' MMMM 'de' yyyy"));
}

QString loadTemplate(QString *error)
{
    QFile file(kTemplatePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        *error = QStringLiteral("No se pudo abrir la plantilla del recibo (%1).")
                     .arg(kTemplatePath);
        return {};
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    return stream.readAll();
}

bool addImages(QTextDocument &document, const QUrl &baseUrl, QString *error)
{
    const QString name = QStringLiteral("logo-seminuevos-watermark.png");
    const QImage image(QStringLiteral(":/resources/images/images/") + name);
    if (image.isNull()) {
        *error = QStringLiteral("No se encontró la imagen %1 del recibo.").arg(name);
        return false;
    }

    document.addResource(QTextDocument::ImageResource,
                         baseUrl.resolved(QUrl(QStringLiteral("../images/") + name)), image);
    return true;
}

} // namespace

QString PaymentReceiptTemplate::fillTemplate(
    const application::CommercialPaymentDto &payment, QString *error)
{
    QString html = loadTemplate(error);
    if (html.isEmpty())
        return {};

    const QLocale locale(QLocale::Spanish, QLocale::Mexico);
    const double amount = payment.paidAmount;
    const QMap<QString, QString> values = {
        {QStringLiteral("Fecha"), dateInSpanish(QDate::currentDate())},
        {QStringLiteral("Costo"), locale.toString(amount, 'f', 2)},
        {QStringLiteral("Costo_Letra"), NumberToWordsEs::convert(amount)},
        {QStringLiteral("Folio"), QString::number(payment.saleFolio)},
        {QStringLiteral("Letra"), QString::number(payment.installmentNumber)},
        {QStringLiteral("Fecha_de_Pago"), dateInSpanish(payment.paidDate)},
    };

    for (auto it = values.cbegin(); it != values.cend(); ++it)
        html.replace(QStringLiteral("[%1]").arg(it.key()), it.value().toHtmlEscaped());

    static const QRegularExpression leftover(
        QStringLiteral("\\[(Fecha|Costo|Costo_Letra|Folio|Letra|Fecha_de_Pago)\\]"));
    const QRegularExpressionMatch match = leftover.match(html);
    if (match.hasMatch()) {
        *error = QStringLiteral("La plantilla del recibo quedó con el campo '%1' sin llenar.")
                     .arg(match.captured(1));
        return {};
    }

    error->clear();
    return html;
}

QString PaymentReceiptTemplate::suggestedFileName(
    const application::CommercialPaymentDto &payment)
{
    return suggestedFileName(QString::number(payment.saleFolio),
                             QString::number(payment.installmentNumber));
}

QString PaymentReceiptTemplate::suggestedFileName(const QString &saleFolio,
                                                    const QString &installmentNumber)
{
    return QStringLiteral("recibo_de_pago_%1_%2.pdf")
        .arg(saleFolio, installmentNumber);
}

bool PaymentReceiptTemplate::writePdf(const QString &html, const QString &outputPath,
                                      QString *error)
{
    QTextDocument document;
    const QUrl templateUrl(
        QStringLiteral("qrc:/resources/templates/payment_receipt_template.html"));
    document.setBaseUrl(templateUrl);
    if (!addImages(document, templateUrl, error))
        return false;

    document.setDefaultFont(QFont(QStringLiteral("Segoe UI"), 9));
    document.setHtml(html);
    document.setDocumentMargin(0);
    document.setUseDesignMetrics(true);

    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(outputPath);
    printer.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
    constexpr qreal kTemplateDpi = 96.0;
    document.setPageSize(printer.pageRect(QPrinter::Inch).size() * kTemplateDpi);
    document.print(&printer);

    const QFileInfo output(outputPath);
    if (!output.exists() || output.size() == 0) {
        *error = QStringLiteral("No se pudo generar el archivo PDF del recibo.");
        return false;
    }

    error->clear();
    return true;
}
