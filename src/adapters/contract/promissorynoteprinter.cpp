#include "adapters/contract/promissorynoteprinter.h"

#include "adapters/contract/numbertowordses.h"

#include <QFile>
#include <QFont>
#include <QIODevice>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPrinter>
#include <QRegularExpression>
#include <QStringConverter>
#include <QStringList>
#include <QTextDocument>
#include <QTextStream>
#include <QtGui/qtextcursor.h>

namespace {

struct TemplateParts {
    QString style;
    QString body;
};

TemplateParts splitTemplate(const QString &rawHtml)
{
    static const QRegularExpression styleRe(
        QStringLiteral("<style[^>]*>(.*?)</style>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bodyRe(
        QStringLiteral("<body[^>]*>(.*?)</body>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);

    QString css;
    const auto styleMatch = styleRe.match(rawHtml);
    if (styleMatch.hasMatch())
        css = styleMatch.captured(1);

    // QTextDocument ignora @page y suele colapsar márgenes negativos / inline-block complejos
    static const QRegularExpression atPageRe(
    QStringLiteral("@page\\s*\\{[^}]*\\}"),
        QRegularExpression::DotMatchesEverythingOption);
    css.remove(atPageRe);

    QString body = rawHtml;
    const auto bodyMatch = bodyRe.match(rawHtml);
    if (bodyMatch.hasMatch())
        body = bodyMatch.captured(1);

    return {css, body};
}

QString loadTemplate(QString *errorMessage)
{
    QFile file(QStringLiteral(":/templates/promissory_note.html"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("No se pudo abrir la plantilla del pagaré.");
        return {};
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    return stream.readAll();
}

QString debtorAddress(const application::SaleBuyerDto &person)
{
    QStringList parts;
    for (const QString &value : {person.streetAddress, person.suburb}) {
        if (!value.trimmed().isEmpty())
            parts << value.trimmed();
    }
    return parts.join(QStringLiteral(", "));
}

QString population(const application::SaleBuyerDto &person)
{
    QStringList parts;
    for (const QString &value : {person.locality, person.state, person.postalCode}) {
        if (!value.trimmed().isEmpty())
            parts << value.trimmed();
    }
    return parts.join(QStringLiteral(", "));
}

QString paymentPage(const QString &sourceTemplate, const application::SaleRegistrationDto &sale,
                    const application::SaleInstallmentDto &installment, int pageIndex)
{
    QString html = sourceTemplate;
    const QLocale locale(QLocale::Spanish, QLocale::Mexico);
    const int term = sale.financing->installments.size();
    const auto replace = [&html](const QString &key, const QString &value) {
        html.replace(QStringLiteral("{{%1}}").arg(key), value.toHtmlEscaped());
    };

    replace(QStringLiteral("installment_number"), QStringLiteral("%1/%2").arg(pageIndex).arg(term));
    replace(QStringLiteral("term"), QString::number(term));
    replace(QStringLiteral("payment_amount"), locale.toCurrencyString(
        installment.expectedAmount, QStringLiteral("$"), 2));
    replace(QStringLiteral("issue_date"), locale.toString(
        sale.saleDate, QStringLiteral("d 'de' MMMM 'de' yyyy")));
    replace(QStringLiteral("creditor"), QStringLiteral("Inmobiliaria y Desarrollo Independencia"));
    replace(QStringLiteral("payment_place"), QStringLiteral("Martínez de la Torre, Ver."));
    replace(QStringLiteral("due_date"), locale.toString(
        installment.dueDate, QStringLiteral("dd/MM/yyyy")));
    replace(QStringLiteral("amount_words"), NumberToWordsEs::convert(installment.expectedAmount));
    replace(QStringLiteral("debtor_name"), sale.buyer.fullName.trimmed());
    replace(QStringLiteral("debtor_address"), debtorAddress(sale.buyer));
    replace(QStringLiteral("debtor_population"), population(sale.buyer));
    replace(QStringLiteral("debtor_phone"), sale.buyer.phone.trimmed());

    application::SaleBuyerDto guarantor;
    if (sale.financing && sale.financing->guarantor)
        guarantor = *sale.financing->guarantor;
    replace(QStringLiteral("guarantor_name"), guarantor.fullName.trimmed());
    replace(QStringLiteral("guarantor_address"), debtorAddress(guarantor));
    replace(QStringLiteral("guarantor_population"), population(guarantor));
    replace(QStringLiteral("guarantor_phone"), guarantor.phone.trimmed());

    static const QRegularExpression leftover(QStringLiteral("\\{\\{([a-z_]+)\\}\\}"));
    const auto match = leftover.match(html);
    if (match.hasMatch())
        return {};
    return html;
}

QString buildSinglePageHtml(const QString &style, const QString &pageBody)
{
    return QStringLiteral(
               "<!DOCTYPE html><html><head><meta charset=\"utf-8\"/>"
               "<style>%1</style></head><body>%2</body></html>")
        .arg(style, pageBody);
}

} // namespace

QStringList PromissoryNotePrinter::renderHtml(const application::SaleRegistrationDto &sale,
                                          QString *errorMessage)
{
    if (errorMessage)
        errorMessage->clear();
    if (!sale.financing || sale.financing->installments.isEmpty()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Calcula la proyección de pagos antes de imprimir los pagarés.");
        return {};
    }
    if (!sale.saleDate.isValid() || sale.buyer.fullName.trimmed().isEmpty()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Faltan datos de la fecha o del deudor para generar los pagarés.");
        return {};
    }

    QString templateError;
    const QString rawTemplate = loadTemplate(&templateError);
    if (rawTemplate.isEmpty()) {
        if (errorMessage)
            *errorMessage = templateError;
        return {};
    }

    const TemplateParts parts = splitTemplate(rawTemplate);
    if (parts.body.isEmpty()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("La plantilla del pagaré no tiene contenido válido.");
        return {};
    }

    QStringList renderedPages;
    int pageIndex = 1;
    for (const application::SaleInstallmentDto &installment : sale.financing->installments) {
        if (!installment.dueDate.isValid() || installment.expectedAmount < 0.0) {
            if (errorMessage)
                *errorMessage = QStringLiteral("La proyección contiene una fecha o importe inválido.");
            return {};
        }

        const QString page = paymentPage(parts.body, sale, installment, pageIndex++);
        if (page.isEmpty()) {
            if (errorMessage)
                *errorMessage = QStringLiteral("No se pudieron completar todos los campos del pagaré.");
            return {};
        }
        renderedPages << buildSinglePageHtml(parts.style, page);
    }

    return renderedPages;
}

PromissoryNotePrinter::Outcome PromissoryNotePrinter::generatePdf(
    const application::SaleRegistrationDto &sale, const QString &outputPath) const
{
    Outcome outcome;
    const QStringList renderedPages = renderHtml(sale, &outcome.errorMessage);
    if (renderedPages.isEmpty())
        return outcome;

    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(outputPath);
    printer.setPageSize(QPageSize(QPageSize::Letter));
    printer.setPageMargins(QMarginsF(7.62, 7.62, 7.62, 7.62), QPageLayout::Millimeter);
    printer.setColorMode(QPrinter::Color);

    QTextDocument fullDocument;
    fullDocument.setDefaultFont(QFont(QStringLiteral("Segoe UI"), 9));
    fullDocument.setDocumentMargin(0);
    fullDocument.setUseDesignMetrics(true);
    fullDocument.setPageSize(printer.pageRect(QPrinter::Inch).size() * 96.0);

    for (int i = 0; i < renderedPages.size(); ++i) {
        if (i == 0) {
            fullDocument.setHtml(renderedPages.at(i));
        } else {
            QTextCursor cursor(&fullDocument);
            cursor.movePosition(QTextCursor::End);

            QTextBlockFormat breakFormat;
            breakFormat.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
            cursor.insertBlock(breakFormat);
            cursor.insertHtml(renderedPages.at(i));
        }
    }

    fullDocument.print(&printer);

    outcome.ok = true;
    return outcome;
}
