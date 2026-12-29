#include "xrayInboundValidator.h"

#include <QCoreApplication>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <optional>

#include "logger.h"

#include "core/models/protocols/xrayInbound.h"
#include "core/models/protocols/xrayInboundSchema.h"
#include "core/utils/constants/protocolConstants.h"
#include "core/utils/networkUtilities.h"

namespace
{
    Logger logger("XrayInboundValidator");

    QString tr(const char *text)
    {
        return QCoreApplication::translate("XrayInboundValidator", text);
    }

    bool isValidDomainName(const QString &text)
    {
        static const QRegularExpression label(QStringLiteral(R"(^[A-Za-z0-9_]([A-Za-z0-9_-]{0,61}[A-Za-z0-9])?\z)"));
        static const QRegularExpression topLevel(QStringLiteral(R"(^([A-Za-z]{2,63}|xn--[A-Za-z0-9-]{1,59})\z)"));
        const QStringList labels = text.split(QLatin1Char('.'));
        if (labels.size() < 2) {
            return false;
        }
        for (int i = 0; i < labels.size() - 1; ++i) {
            if (!label.match(labels.at(i)).hasMatch()) {
                return false;
            }
        }
        return topLevel.match(labels.last()).hasMatch();
    }

    bool isValidHost(const QString &text, bool allowIpv6 = false)
    {
        if (text.isEmpty() || text.length() > 253 || text.contains(QLatin1Char('*'))) {
            return false;
        }
        const QHostAddress address(text);
        if (address.protocol() == QHostAddress::IPv4Protocol) {
            return NetworkUtilities::checkIPv4Format(text);
        }
        if (address.protocol() == QHostAddress::IPv6Protocol) {
            return allowIpv6;
        }
        static const QRegularExpression onlyDigits(QStringLiteral(R"(^\d+$)"));
        return !onlyDigits.match(text).hasMatch() && isValidDomainName(text);
    }

    bool isIpAddress(const QString &text)
    {
        const QHostAddress address(text);
        return address.protocol() == QHostAddress::IPv4Protocol || address.protocol() == QHostAddress::IPv6Protocol;
    }

    constexpr qint64 int32Max = 2147483647;

    bool isWholeNumber(const QJsonValue &value, qint64 low, qint64 high)
    {
        const double number = value.toDouble();
        return value.isDouble() && number >= low && number <= high && number == std::floor(number);
    }

    struct IntRange
    {
        bool present = false;
        bool valid = true;
        qint64 from = 0;
        qint64 to = 0;
    };

    IntRange readRange(const QJsonValue &value, bool allowNegative)
    {
        IntRange range;
        if (value.isUndefined() || value == QJsonValue(QString())) {
            return range;
        }
        range.present = true;
        if (value.isDouble()) {
            range.valid = isWholeNumber(value, allowNegative ? -int32Max : 0, int32Max);
            range.from = range.to = range.valid ? value.toInteger() : 0;
            return range;
        }
        static const QRegularExpression unsignedRange(QStringLiteral(R"(^(\d+)(?:-(\d+))?\z)"));
        static const QRegularExpression signedRange(QStringLiteral(R"(^(-?\d+)(?:-(-?\d+))?\z)"));
        const QRegularExpressionMatch match = (allowNegative ? signedRange : unsignedRange).match(value.toString());
        if (!value.isString() || !match.hasMatch()) {
            range.valid = false;
            return range;
        }
        bool fromOk = false;
        bool toOk = true;
        range.from = match.captured(1).toLongLong(&fromOk);
        range.to = match.captured(2).isEmpty() ? range.from : match.captured(2).toLongLong(&toOk);
        range.valid = fromOk && toOk && std::abs(range.from) <= int32Max && std::abs(range.to) <= int32Max;
        return range;
    }

    void appendIssue(QList<amnezia::XrayInboundIssue> &issues, const amnezia::XrayInboundIssue &issue)
    {
        const bool lineReported =
                std::any_of(issues.cbegin(), issues.cend(),
                            [&issue](const amnezia::XrayInboundIssue &other) { return other.line == issue.line; });
        if (!lineReported) {
            issues.append(issue);
        }
    }

    QString withFix(QString text, const amnezia::XrayInboundFix &fix)
    {
        return text.replace(fix.offset, fix.length, fix.text);
    }

    struct Place
    {
        int line = 1;
        int keyOffset = 0;
        int keyLength = 0;
        int valueOffset = 0;
        int valueLength = 0;
    };

    class LineTrackingParser
    {
    public:
        LineTrackingParser(const QString &text, bool alreadyRepaired) : m_text(text), m_alreadyRepaired(alreadyRepaired)
        {
        }

        QJsonValue parse()
        {
            skipSpaces();
            if (atEnd()) {
                fail(tr("JSON ends unexpectedly"));
                return {};
            }
            if (!isOneOf(peek(), QLatin1String("{["))) {
                const int bracket = m_text.indexOf(QLatin1Char('{'), m_pos);
                int key = m_pos;
                while (key < m_text.size() && key != bracket && !isKeyAt(key)) {
                    ++key;
                }
                if (key < m_text.size() && key != bracket) {
                    abort(tr("missing opening {"), here(), { key, 0, QStringLiteral("{") });
                    return {};
                }
                fail(tr("unexpected text"));
                if (bracket < 0) {
                    return {};
                }
                advanceBy(bracket - m_pos);
            }
            const QJsonValue value = parseValue(QString());
            const Position closing = m_lastTokenPosition;
            skipSpaces();
            if (!atEnd() && (value.isObject() || m_errors.isEmpty())) {
                if (isKeyAt(peek() == QLatin1Char(',') ? skipSpacesFrom(m_pos + 1) : m_pos)) {
                    abort(tr("unexpected closing bracket"), closing, { m_lastTokenEnd - 1, 1, QString() });
                } else {
                    const int length = m_text.size() - m_pos;
                    const int visibleLength = QStringView(m_text).mid(m_pos).trimmed().size();
                    abort(tr("unexpected text after the end of JSON"), here(), { m_pos, length, QString() },
                          { { m_pos, visibleLength, QString() } });
                }
            }
            return value;
        }

        const std::optional<amnezia::XrayInboundFix> &repair() const
        {
            return m_repair;
        }

        const QList<amnezia::XrayInboundIssue> &errors() const
        {
            return m_errors;
        }
        const QHash<QString, Place> &places() const
        {
            return m_places;
        }

    private:
        using Fix = std::optional<amnezia::XrayInboundFix>;

        struct Position
        {
            int line = 1;
            int column = 1;
            int offset = 0;
        };

        struct OpenBracket
        {
            QChar bracket;
            Position position;
        };

        struct UnmatchedClosings
        {
            int first = -1;
            int count = 0;
        };

        static QChar closingFor(QChar bracket)
        {
            return bracket == QLatin1Char('{') ? QLatin1Char('}') : QLatin1Char(']');
        }

        static bool isOneOf(QChar c, QLatin1String characters)
        {
            return characters.contains(c);
        }

        static bool isJsonSpace(QChar c)
        {
            return isOneOf(c, QLatin1String(" \t\n\r"));
        }

        QChar charAt(int pos) const
        {
            return pos >= 0 && pos < m_text.size() ? m_text.at(pos) : QChar();
        }

        QChar peek() const
        {
            return charAt(m_pos);
        }

        bool atEnd() const
        {
            return m_pos >= m_text.size();
        }

        bool startsWith(QLatin1String prefix) const
        {
            return QStringView(m_text).mid(m_pos).startsWith(prefix);
        }

        Position here() const
        {
            return { m_line, m_column, m_pos };
        }

        QChar advance()
        {
            const QChar c = m_text.at(m_pos++);
            if (c == QLatin1Char('\n')) {
                ++m_line;
                m_column = 1;
            } else {
                ++m_column;
            }
            return c;
        }

        void advanceBy(int count)
        {
            for (int k = 0; k < count && !atEnd(); ++k) {
                advance();
            }
        }

        void skipSpaces()
        {
            while (!atEnd()) {
                const QChar c = peek();
                if (isJsonSpace(c)) {
                    advance();
                } else if (c.isSpace() || c == QChar(QChar::ByteOrderMark)) {
                    failInvisible(c, here(), m_pos);
                    advance();
                } else if (c == QLatin1Char('#') || startsWith(QLatin1String("//"))) {
                    failComment();
                    while (!atEnd() && peek() != QLatin1Char('\n')) {
                        advance();
                    }
                } else if (startsWith(QLatin1String("/*"))) {
                    failComment();
                    while (!atEnd() && !startsWith(QLatin1String("*/"))) {
                        advance();
                        failComment();
                    }
                    advanceBy(2);
                } else if (isStrayQuote()) {
                    failQuote(tr("unexpected quote"), here(), removal());
                    advance();
                } else {
                    return;
                }
            }
        }

        bool isStrayQuote() const
        {
            if (peek() != QLatin1Char('"')) {
                return false;
            }
            if (charAt(m_pos + 1) == QLatin1Char('"')) {
                const QChar next = charAt(m_pos + 2);
                return next.isLetterOrNumber() || next == QLatin1Char('_');
            }
            int pos = skipBlanksFrom(m_pos + 1);
            if (!isOneOf(charAt(pos), QLatin1String("{}[],:"))) {
                return false;
            }
            while (isOneOf(charAt(pos), QLatin1String("{}[],: \t"))) {
                ++pos;
            }
            return pos >= m_text.size() || charAt(pos) == QLatin1Char('\n');
        }

        int skipBlanksFrom(int pos) const
        {
            while (isOneOf(charAt(pos), QLatin1String(" \t"))) {
                ++pos;
            }
            return pos;
        }

        int skipSpacesFrom(int pos) const
        {
            while (pos < m_text.size() && m_text.at(pos).isSpace()) {
                ++pos;
            }
            return pos;
        }

        int stringEnd(int pos) const
        {
            ++pos;
            while (pos < m_text.size() && !isOneOf(m_text.at(pos), QLatin1String("\"\n"))) {
                pos += m_text.at(pos) == QLatin1Char('\\') ? 2 : 1;
            }
            return pos;
        }

        bool isKeyAt(int pos) const
        {
            if (charAt(pos) != QLatin1Char('"')) {
                return false;
            }
            const int end = stringEnd(pos);
            return charAt(end) == QLatin1Char('"') && charAt(skipBlanksFrom(end + 1)) == QLatin1Char(':');
        }

        bool isUnquotedKey() const
        {
            const int end = tokenEnd(m_pos);
            return end > m_pos && charAt(skipBlanksFrom(end)) == QLatin1Char(':');
        }

        bool isLonelyString() const
        {
            if (peek() != QLatin1Char('"') || isKeyAt(m_pos)) {
                return false;
            }
            const int end = stringEnd(m_pos);
            return charAt(end) == QLatin1Char('"') && isOneOf(charAt(skipSpacesFrom(end + 1)), QLatin1String(",]"));
        }

        bool isValueAfterSeparator() const
        {
            const int next = skipBlanksFrom(m_pos + 1);
            return next < m_text.size() && !isOneOf(m_text.at(next), QLatin1String("\r\n,:}]")) && !isKeyAt(next);
        }

        bool isStrayText() const
        {
            if (atEnd() || isOneOf(peek(), QLatin1String(",}]{[\"")) || isUnquotedKey()) {
                return false;
            }
            const QChar next = charAt(m_pos + 1);
            return peek() != QLatin1Char('\'') || next.isSpace() || isOneOf(next, QLatin1String(",}]"));
        }

        int tokenEnd(int pos) const
        {
            while (pos < m_text.size() && !m_text.at(pos).isSpace()
                   && !isOneOf(m_text.at(pos), QLatin1String(",:{}[]\""))) {
                ++pos;
            }
            return pos;
        }

        UnmatchedClosings unmatchedClosings(int from) const
        {
            UnmatchedClosings result;
            int depth = 0;
            for (int pos = from; pos < m_text.size(); ++pos) {
                const QChar c = m_text.at(pos);
                if (c == QLatin1Char('"')) {
                    pos = stringEnd(pos);
                } else if (isOneOf(c, QLatin1String("{["))) {
                    ++depth;
                } else if (isOneOf(c, QLatin1String("}]"))) {
                    if (depth > 0) {
                        --depth;
                        continue;
                    }
                    if (result.count++ == 0) {
                        result.first = pos;
                    }
                }
            }
            return result;
        }

        bool hasExtraClosing(int from) const
        {
            return unmatchedClosings(from).count > m_open.size();
        }

        bool lacksClosing(int from) const
        {
            return unmatchedClosings(from).count < m_open.size();
        }

        QChar firstUnmatchedClosing(int from) const
        {
            const int pos = unmatchedClosings(from).first;
            return pos < 0 ? QChar() : m_text.at(pos);
        }

        QString literal() const
        {
            static const QRegularExpression pattern(
                    QStringLiteral(R"(^(?:-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?|true|false|null))"));
            return pattern.match(m_text.mid(m_pos, 64)).captured(0);
        }

        amnezia::XrayInboundFix removal() const
        {
            return { m_pos, 1, QString() };
        }

        bool isSingleCharacter() const
        {
            return isOneOf(peek(), QLatin1String(",:")) || tokenEnd(m_pos + 1) == m_pos + 1;
        }

        Fix straightQuotes() const
        {
            static const QString quotes = QStringLiteral(R"('`\x{2018}\x{2019}\x{201C}-\x{201E}\x{AB}\x{BB})");
            static const QRegularExpression pattern(QStringLiteral(R"([%1]([^%1"\\\n]*)[%1])").arg(quotes));
            return quoted(pattern);
        }

        Fix addedQuotes() const
        {
            static const QRegularExpression pattern(
                    QStringLiteral(R"(([A-Za-z_@][A-Za-z0-9_@./-]*)(?=[ \t]*(?:[:,\]}\r\n]|\z)))"));
            return quoted(pattern);
        }

        Fix quoted(const QRegularExpression &pattern) const
        {
            const QRegularExpressionMatch match = pattern.match(m_text, m_pos, QRegularExpression::NormalMatch,
                                                                QRegularExpression::AnchorAtOffsetMatchOption);
            if (!match.hasMatch()) {
                return std::nullopt;
            }
            return amnezia::XrayInboundFix { m_pos, int(match.capturedLength()),
                                             QStringLiteral("\"%1\"").arg(match.captured(1)) };
        }

        void fail(const QString &message, const Fix &fix = std::nullopt)
        {
            fail(message, here(), fix);
        }

        void fail(const QString &message, const Position &position, const Fix &fix = std::nullopt)
        {
            if (m_repair) {
                return;
            }
            amnezia::XrayInboundIssue error;
            error.line = position.line;
            error.column = position.column;
            error.message = message;
            error.fix = fix;
            appendIssue(m_errors, error);
        }

        void failQuote(const QString &message, const Position &position, const Fix &fix = std::nullopt)
        {
            fail(message, position, fix);
            m_quotesBroken = true;
        }

        void abort(const QString &message, const Position &position, const amnezia::XrayInboundFix &repair)
        {
            abort(message, position, repair, repair);
        }

        void abort(const QString &message, const Position &position, const amnezia::XrayInboundFix &repair, const Fix &fix)
        {
            fail(message, position, fix);
            m_repair = repair;
            m_pos = m_text.size();
        }

        void failInvisible(QChar c, const Position &position, int offset)
        {
            const QString code = QString::number(c.unicode(), 16).toUpper().rightJustified(4, QLatin1Char('0'));
            fail(tr("invisible character U+%1, delete it").arg(code), position,
                 amnezia::XrayInboundFix { offset, 1, QString() });
        }

        void failComment()
        {
            fail(tr("comments are not supported"));
        }

        void failUnexpectedEnd(QChar closing)
        {
            if (m_repair) {
                return;
            }
            if (!m_alreadyRepaired && !m_quotesBroken) {
                fail(tr("missing closing %1").arg(closing), m_lastTokenPosition);
            }
            m_repair = amnezia::XrayInboundFix { m_lastTokenEnd, 0, closing };
        }

        void remember(const QString &token, const Position &position)
        {
            m_lastToken = token.size() > 40 ? token.left(37) + QStringLiteral("...") : token;
            m_lastTokenPosition = position;
            m_lastTokenEnd = m_pos;
        }

        void rememberScalar(const QString &token, const Position &position, const QString &path)
        {
            remember(token, position);
            Place &place = m_places[path];
            place.valueOffset = position.offset;
            place.valueLength = m_pos - position.offset;
        }

        void abortOnWrongClosing()
        {
            const int openCount = m_open.size();
            const QChar expected = closingFor(m_open.last().bracket);
            const bool closesOuter = openCount > 1 && closingFor(m_open.at(openCount - 2).bracket) == peek();
            if (closesOuter && lacksClosing(m_pos)) {
                abort(tr("missing closing %1").arg(expected), m_lastTokenPosition, { m_pos, 0, expected });
            } else if (hasExtraClosing(m_pos)) {
                abort(tr("unexpected closing bracket"), here(), { m_pos, 1, QString() });
            } else {
                abort(tr("%1 was expected instead of %2").arg(expected).arg(peek()), here(), { m_pos, 1, expected });
            }
        }

        void abortOnUnexpectedBracket()
        {
            abort(tr("unexpected %1").arg(peek()), here(), { m_pos, 1, QString() });
        }

        void abortOnObjectInsteadOfArray()
        {
            const Position opening = m_open.last().position;
            if (lacksClosing(m_pos)) {
                abort(tr("unexpected %1").arg(QLatin1Char('{')), opening, { opening.offset, 1, QString() });
            } else {
                abort(tr("[ was expected instead of {"), opening, { opening.offset, 1, QStringLiteral("[") });
            }
        }

        QString parseString(bool isKey = false)
        {
            const int start = m_pos;
            const Position opening = here();
            advance();
            QString out;
            while (true) {
                if (atEnd()) {
                    failQuote(tr("missing closing quote"), opening);
                    return out;
                }
                const QChar c = advance();
                if (c == QLatin1Char('"')) {
                    return out;
                }
                if (c == QLatin1Char('\n')) {
                    failQuote(tr("missing closing quote"), opening);
                    const int colon = m_text.indexOf(QLatin1Char(':'), start);
                    if (isKey && colon >= 0 && colon < m_pos) {
                        m_pos = colon;
                        m_line = opening.line;
                        m_column = opening.column + colon - start;
                        return m_text.mid(start + 1, colon - start - 1);
                    }
                    return out;
                }
                if (c.unicode() < 0x20) {
                    failInvisible(c, opening, m_pos - 1);
                }
                if (c != QLatin1Char('\\')) {
                    out.append(c);
                    continue;
                }
                if (atEnd()) {
                    continue;
                }
                const QChar e = advance();
                switch (e.unicode()) {
                case 'n': out.append(QLatin1Char('\n')); break;
                case 't': out.append(QLatin1Char('\t')); break;
                case 'r': out.append(QLatin1Char('\r')); break;
                case 'b': out.append(QLatin1Char('\b')); break;
                case 'f': out.append(QLatin1Char('\f')); break;
                case '"': out.append(QLatin1Char('"')); break;
                case '\\': out.append(QLatin1Char('\\')); break;
                case '/': out.append(QLatin1Char('/')); break;
                case 'u': {
                    static const QRegularExpression fourHexDigits(QStringLiteral("^[0-9a-fA-F]{4}\\z"));
                    const QString hex = m_text.mid(m_pos, 4);
                    if (!fourHexDigits.match(hex).hasMatch()) {
                        fail(tr("invalid escape sequence"), opening);
                        break;
                    }
                    advanceBy(4);
                    out.append(QChar(hex.toUShort(nullptr, 16)));
                    break;
                }
                case '\n': fail(tr("invalid escape sequence"), opening); return out;
                default: fail(tr("invalid escape sequence"), opening); break;
                }
            }
        }

        QString skipToken()
        {
            const Position position = here();
            const int start = m_pos;
            advanceBy(tokenEnd(m_pos + 1) - m_pos);
            const QString token = m_text.mid(start, m_pos - start);
            remember(token, position);
            return token;
        }

        void skipTextBefore(QLatin1String characters)
        {
            int end = m_pos;
            while (end < m_text.size() && !isOneOf(m_text.at(end), QLatin1String(",{}[]\"\n:"))) {
                ++end;
            }
            if (end > m_pos && isOneOf(charAt(end), characters)) {
                const bool single = QStringView(m_text).mid(m_pos, end - m_pos).trimmed().size() == 1;
                fail(tr("unexpected text"), single ? Fix(removal()) : std::nullopt);
                advanceBy(end - m_pos);
            }
        }

        bool takeComma()
        {
            if (peek() != QLatin1Char(',')) {
                return false;
            }
            m_lastCommaPosition = here();
            advance();
            return true;
        }

        void skipUnexpectedText()
        {
            Fix fix;
            if (isSingleCharacter()) {
                fix = removal();
                if (isOneOf(charAt(skipSpacesFrom(m_pos + 1)), QLatin1String("\"{"))) {
                    fix->text = QStringLiteral(",");
                }
            }
            fail(tr("unexpected text"), fix);
            skipToken();
            skipSpaces();
        }

        static QString ownKey(const QString &path)
        {
            return path.section(QLatin1Char('.'), -1).section(QLatin1Char('['), 0, 0);
        }

        static QString childPath(const QString &path, const QString &key)
        {
            return path.isEmpty() ? key : path + QLatin1Char('.') + key;
        }

        bool isRepeatedOpening(const QString &path, const QString &key) const
        {
            return !path.isEmpty() && key == ownKey(path) && peek() == QLatin1Char(':')
                    && !amnezia::xrayInboundSchema::keyAt(childPath(path, key))
                    && isOneOf(charAt(skipSpacesFrom(m_pos + 1)), QLatin1String("{["));
        }

        void abortOnRepeatedOpening(const QString &key, const Position &position)
        {
            const int length = skipSpacesFrom(m_pos + 1) + 1 - position.offset;
            const int lineBreaks = QStringView(m_text).mid(position.offset, length).count(QLatin1Char('\n'));
            abort(tr("duplicate key \"%1\"").arg(key), position,
                  { position.offset, length, QString(lineBreaks, QLatin1Char('\n')) }, std::nullopt);
        }

        void parseMember(QJsonObject &object, const QString &path)
        {
            const Position position = here();
            const Position previousToken = m_lastTokenPosition;
            const int previousTokenEnd = m_lastTokenEnd;
            const QString key = parseString(true);
            remember(QStringLiteral("\"%1\"").arg(key), position);
            const int keyLength = m_pos - position.offset;
            skipSpaces();
            if (isRepeatedOpening(path, key)) {
                abortOnRepeatedOpening(key, position);
                return;
            }
            if (amnezia::xrayInboundSchema::belongsToOuterLevel(path, key) && lacksClosing(position.offset)) {
                const QChar closing = closingFor(m_open.last().bracket);
                abort(tr("missing closing %1").arg(closing), previousToken, { previousTokenEnd, 0, closing });
                return;
            }
            skipTextBefore(QLatin1String(":"));
            if (peek() == QLatin1Char(':')) {
                advance();
            } else {
                Fix fix;
                if (isOneOf(peek(), QLatin1String("=;")) || (peek() == QLatin1Char(',') && isValueAfterSeparator())) {
                    fix = { m_pos, startsWith(QLatin1String("=>")) ? 2 : 1, QStringLiteral(":") };
                }
                fail(tr("missing colon after key \"%1\"").arg(key), position, fix);
                if (peek() == QLatin1Char(',') && isValueAfterSeparator()) {
                    advance();
                } else if (m_line != position.line && isKeyAt(m_pos)) {
                    return;
                }
            }
            parseMemberValue(object, path, key, position, keyLength);
        }

        void parseUnquotedMember(QJsonObject &object, const QString &path)
        {
            const Position position = here();
            QString key = skipToken();
            key.remove(QLatin1Char('\''));
            skipSpaces();
            if (peek() == QLatin1Char(':')) {
                advance();
                parseMemberValue(object, path, key, position);
            }
        }

        bool lacksArrayOpening(const QString &memberPath) const
        {
            using Type = amnezia::xrayInboundSchema::Type;
            const amnezia::xrayInboundSchema::Key *key = amnezia::xrayInboundSchema::keyAt(memberPath);
            return key && (key->type == Type::Array || key->type == Type::StringList) && !atEnd()
                    && peek() != QLatin1Char('[') && m_open.last().bracket == QLatin1Char('{') && hasExtraClosing(m_pos)
                    && firstUnmatchedClosing(m_pos) == QLatin1Char(']');
        }

        void parseMemberValue(QJsonObject &object, const QString &path, const QString &key, const Position &position,
                              int keyLength = 0)
        {
            skipSpaces();
            while (peek() == QLatin1Char(':') || (peek() == QLatin1Char(',') && isValueAfterSeparator())) {
                fail(tr("unexpected text"), removal());
                advance();
                skipSpaces();
            }
            if (object.contains(key)) {
                fail(tr("duplicate key \"%1\"").arg(key), position);
            }
            const QString memberPath = childPath(path, key);
            m_places.insert(memberPath, { position.line, position.offset, keyLength });
            const bool keyFollows = isKeyAt(m_pos);
            const bool lacksArray = lacksArrayOpening(memberPath);
            if (lacksArray || (keyFollows && hasExtraClosing(m_pos))) {
                const bool array = lacksArray || firstUnmatchedClosing(m_pos) == QLatin1Char(']');
                abort(tr("missing opening bracket after \"%1\"").arg(key), position,
                      { m_pos, 0, array ? QStringLiteral("[") : QStringLiteral("{") });
                return;
            }
            if (keyFollows || atEnd() || isOneOf(peek(), QLatin1String(",}]"))) {
                fail(tr("missing value after \"%1\"").arg(key), position);
                return;
            }
            const QJsonValue value = parseValue(memberPath);
            if (!value.isUndefined()) {
                object.insert(key, value);
            }
        }

        bool isArrayWithoutKey(const QString &path) const
        {
            const amnezia::xrayInboundSchema::Key *own = amnezia::xrayInboundSchema::keyAt(path);
            const bool holdsKeys = path.isEmpty() || path.endsWith(QLatin1Char(']'))
                    || (own && own->type == amnezia::xrayInboundSchema::Type::Object);
            if (!holdsKeys || !hasExtraClosing(m_pos) || firstUnmatchedClosing(m_pos) != QLatin1Char(']')) {
                return false;
            }
            const int next = skipSpacesFrom(unmatchedClosings(m_pos).first + 1);
            return charAt(next) == QLatin1Char('}')
                    || (charAt(next) == QLatin1Char(',') && isKeyAt(skipSpacesFrom(next + 1)));
        }

        void parseWrongMember(QJsonObject &object, const QString &path)
        {
            const Position position = here();
            Fix fix = straightQuotes();
            if (!fix && isUnquotedKey()) {
                fix = addedQuotes();
            } else if (!fix && isSingleCharacter()) {
                fix = removal();
            }
            failQuote(peek() == QLatin1Char('\'') ? tr("keys and strings use double quotes")
                                                  : tr("a string in double quotes was expected"),
                      position, fix);
            if (peek() == QLatin1Char(':') && isValueAfterSeparator()) {
                advance();
                parseMemberValue(object, path, QString(), position);
            } else if (peek() != QLatin1Char(',')) {
                parseUnquotedMember(object, path);
            }
        }

        void skipStringBeforeClosing()
        {
            if (peek() != QLatin1Char('"') || isKeyAt(m_pos)) {
                return;
            }
            const int end = stringEnd(m_pos);
            if (charAt(end) == QLatin1Char('"') && charAt(skipSpacesFrom(end + 1)) == QLatin1Char('}')) {
                fail(tr("unexpected text"));
                parseString();
                skipSpaces();
            }
        }

        QJsonObject parseObject(const QString &path)
        {
            advance();
            QJsonObject object;
            bool afterComma = false;
            while (true) {
                skipSpaces();
                const QChar c = peek();
                if (atEnd()) {
                    failUnexpectedEnd(QLatin1Char('}'));
                    return object;
                }
                if (c == QLatin1Char('}')) {
                    if (afterComma && hasExtraClosing(m_pos)) {
                        abort(tr("unexpected closing bracket"), here(), { m_pos, 1, QString() });
                        return object;
                    }
                    if (afterComma) {
                        fail(tr("unexpected comma before }"), m_lastCommaPosition,
                             amnezia::XrayInboundFix { m_lastCommaPosition.offset, 1, QString() });
                    }
                    advance();
                    return object;
                }
                if (c == QLatin1Char(']')) {
                    abortOnWrongClosing();
                    return object;
                }
                const bool bracket = isOneOf(c, QLatin1String("{["));
                if (bracket || isLonelyString()) {
                    if (isArrayWithoutKey(path)) {
                        abort(tr("missing key and [ before %1").arg(c), here(), { m_pos, 0, QStringLiteral("\"\": [") });
                        return object;
                    }
                    if (object.isEmpty() && firstUnmatchedClosing(m_pos) == QLatin1Char(']')) {
                        abortOnObjectInsteadOfArray();
                        return object;
                    }
                }
                if (bracket) {
                    if (!hasExtraClosing(m_pos + 1)) {
                        abortOnUnexpectedBracket();
                        return object;
                    }
                    fail(tr("missing key before %1").arg(c));
                    parseMemberValue(object, path, QString(), here());
                    skipSpaces();
                    afterComma = takeComma();
                    continue;
                }
                if (c == QLatin1Char('"')) {
                    parseMember(object, path);
                } else {
                    parseWrongMember(object, path);
                }
                skipSpaces();
                const QString memberToken = m_lastToken;
                const Position memberTokenPosition = m_lastTokenPosition;
                const amnezia::XrayInboundFix comma { m_lastTokenEnd, 0, QStringLiteral(",") };
                skipStringBeforeClosing();
                while (isStrayText()) {
                    skipUnexpectedText();
                }
                afterComma = takeComma();
                if (afterComma || atEnd() || isOneOf(peek(), QLatin1String("}]"))) {
                    continue;
                }
                if (!isOneOf(peek(), QLatin1String("{["))) {
                    fail(tr("missing comma after %1").arg(memberToken), memberTokenPosition,
                         isKeyAt(m_pos) ? Fix(comma) : std::nullopt);
                } else if (!hasExtraClosing(m_pos + 1)) {
                    abortOnUnexpectedBracket();
                    return object;
                }
            }
        }

        QJsonArray parseArray(const QString &path)
        {
            advance();
            QJsonArray array;
            bool afterComma = false;
            while (true) {
                skipSpaces();
                if (atEnd()) {
                    failUnexpectedEnd(QLatin1Char(']'));
                    return array;
                }
                if (peek() == QLatin1Char(']')) {
                    if (afterComma) {
                        fail(tr("unexpected comma before ]"), m_lastCommaPosition,
                             amnezia::XrayInboundFix { m_lastCommaPosition.offset, 1, QString() });
                    }
                    advance();
                    return array;
                }
                if (peek() == QLatin1Char('}')) {
                    abortOnWrongClosing();
                    return array;
                }
                const Position previousToken = m_lastTokenPosition;
                const int previousTokenEnd = m_lastTokenEnd;
                array.append(parseValue(QStringLiteral("%1[%2]").arg(path).arg(array.size())));
                skipSpaces();
                const QString elementToken = m_lastToken;
                const Position elementTokenPosition = m_lastTokenPosition;
                const amnezia::XrayInboundFix comma { m_lastTokenEnd, 0, QStringLiteral(",") };
                while (!atEnd() && !isOneOf(peek(), QLatin1String(",}]{[\":")) && literal().isEmpty()) {
                    skipUnexpectedText();
                }
                afterComma = takeComma();
                if (afterComma || atEnd() || isOneOf(peek(), QLatin1String("}]"))) {
                    continue;
                }
                if (peek() != QLatin1Char(':')) {
                    const bool betweenElements = isOneOf(charAt(comma.offset - 1), QLatin1String("\"}]"))
                            && isOneOf(peek(), QLatin1String("\"{"));
                    fail(tr("missing comma after %1").arg(elementToken), elementTokenPosition,
                         betweenElements ? Fix(comma) : std::nullopt);
                } else if (!m_lastToken.startsWith(QLatin1Char('"'))
                           || isOneOf(charAt(skipSpacesFrom(m_pos + 1)), QLatin1String(",]}"))) {
                    fail(tr("unexpected text"), removal());
                    advance();
                    skipSpaces();
                    afterComma = takeComma();
                } else {
                    abortOnKeyInArray(path, array.size(), previousToken, previousTokenEnd);
                    return array;
                }
            }
        }

        bool isObjectInBrackets(const QString &path) const
        {
            using Type = amnezia::xrayInboundSchema::Type;
            const amnezia::xrayInboundSchema::Key *own = amnezia::xrayInboundSchema::keyAt(path);
            if (path.isEmpty() || (own && own->type == Type::Object)) {
                return true;
            }
            if (own && own->type == Type::Array) {
                return false;
            }
            const int closing = unmatchedClosings(m_pos).first;
            const bool insideArray = m_open.size() > 1 && m_open.at(m_open.size() - 2).bracket == QLatin1Char('[');
            return insideArray
                    || (charAt(closing) == QLatin1Char('}') && charAt(skipSpacesFrom(closing + 1)) != QLatin1Char(']'));
        }

        void abortOnKeyInArray(const QString &path, int elementCount, const Position &previousToken, int previousTokenEnd)
        {
            const QString key = ownKey(path);
            if (m_lastToken == QStringLiteral("\"%1\"").arg(key)
                && charAt(skipSpacesFrom(m_pos + 1)) == QLatin1Char('[')) {
                abortOnRepeatedOpening(key, m_lastTokenPosition);
            } else if (elementCount > 1 && charAt(previousTokenEnd - 1) == QLatin1Char('}') && hasExtraClosing(m_pos)) {
                abort(tr("unexpected closing bracket"), previousToken, { previousTokenEnd - 1, 1, QString() });
            } else if (elementCount > 1) {
                abort(tr("missing closing %1").arg(QLatin1Char(']')), previousToken,
                      { previousTokenEnd, 0, QStringLiteral("]") });
            } else if (isObjectInBrackets(path)) {
                const Position opening = m_open.last().position;
                abort(tr("{ was expected instead of ["), opening, { opening.offset, 1, QStringLiteral("{") });
            } else {
                abort(tr("missing opening { before %1").arg(m_lastToken), m_lastTokenPosition,
                      { m_lastTokenPosition.offset, 0, QStringLiteral("{") });
            }
        }

        void skipStringBeforeBracket()
        {
            if (peek() != QLatin1Char('"')) {
                return;
            }
            const int end = stringEnd(m_pos);
            const int next = skipBlanksFrom(end + 1);
            if (charAt(end) == QLatin1Char('"') && isOneOf(charAt(next), QLatin1String("{["))
                && hasExtraClosing(next + 1)) {
                fail(tr("unexpected text"));
                advanceBy(next - m_pos);
            }
        }

        QJsonValue parseValue(const QString &path)
        {
            skipStringBeforeBracket();
            skipTextBefore(QLatin1String("{["));
            if (!m_places.contains(path)) {
                m_places.insert(path, { m_line });
            }
            const QChar c = peek();
            const Position position = here();
            const bool nestedArray =
                    c == QLatin1Char('[') && !m_open.isEmpty() && m_open.last().bracket == QLatin1Char('[');
            if (nestedArray && !hasExtraClosing(m_pos + 1)) {
                abortOnUnexpectedBracket();
                return QJsonValue::Undefined;
            }
            if (isOneOf(c, QLatin1String("{["))) {
                m_open.append({ c, position });
                m_lastTokenEnd = m_pos + 1;
                const QJsonValue value =
                        c == QLatin1Char('{') ? QJsonValue(parseObject(path)) : QJsonValue(parseArray(path));
                m_open.removeLast();
                remember(closingFor(c), here());
                return value;
            }
            if (c == QLatin1Char('"')) {
                const QString value = parseString();
                rememberScalar(QStringLiteral("\"%1\"").arg(value), position, path);
                return value;
            }
            const QString token = literal();
            if (!token.isEmpty()) {
                advanceBy(token.size());
                rememberScalar(token, position, path);
                if (token == QLatin1String("null")) {
                    return QJsonValue::Null;
                }
                const bool isTrue = token == QLatin1String("true");
                return isTrue || token == QLatin1String("false") ? QJsonValue(isTrue) : QJsonValue(token.toDouble());
            }
            Fix fix = straightQuotes();
            const bool beforeString = charAt(skipSpacesFrom(m_pos + 1)) == QLatin1Char('"');
            if (!fix && (c == QLatin1Char(',') || (beforeString && isSingleCharacter()))) {
                fix = removal();
            }
            const amnezia::xrayInboundSchema::Key *own = amnezia::xrayInboundSchema::keyAt(path);
            const bool stringExpected = own && own->type == amnezia::xrayInboundSchema::Type::String;
            const Fix unquotedString = !fix && stringExpected && !isUnquotedKey() ? addedQuotes() : std::nullopt;
            if (c == QLatin1Char('\'')) {
                failQuote(tr("keys and strings use double quotes"), position, fix);
            } else if (unquotedString) {
                fail(tr("a string in double quotes was expected"), unquotedString);
            } else {
                fail(tr("unexpected value"), fix);
            }
            if (!isOneOf(c, QLatin1String(",}]"))) {
                skipToken();
            }
            return QJsonValue::Undefined;
        }

        const QString &m_text;
        const bool m_alreadyRepaired;
        int m_pos = 0;
        int m_line = 1;
        int m_column = 1;
        bool m_quotesBroken = false;
        std::optional<amnezia::XrayInboundFix> m_repair;
        QList<OpenBracket> m_open;
        QList<amnezia::XrayInboundIssue> m_errors;
        QString m_lastToken;
        Position m_lastTokenPosition;
        int m_lastTokenEnd = 0;
        Position m_lastCommaPosition;
        QHash<QString, Place> m_places;
    };

    class Rules
    {
    public:
        Rules(const QJsonObject &inbound, const QHash<QString, Place> &places, QList<amnezia::XrayInboundIssue> &issues,
              bool bracketsRepaired)
            : m_sourcePlaces(places), m_issues(issues), m_partial(!issues.isEmpty()), m_bracketsRepaired(bracketsRepaired)
        {
            m_places.insert(QString(), places.value(QString()));
            m_inbound = checkedObject(inbound, QString(), QString(), QString());
        }

        void run()
        {
            const QString protocol = m_inbound.value(QStringLiteral("protocol")).toString();
            if (protocol != QLatin1String("vless")) {
                add(QStringLiteral("protocol"),
                    protocol.isEmpty() ? tr("Protocol must be vless")
                                       : tr("Protocol must be vless, not %1").arg(protocol),
                    QStringLiteral("\"vless\""));
            }

            const QJsonValue port = m_inbound.value(QStringLiteral("port"));
            if (!isWholeNumber(port, 1, 65535)) {
                const int number = port.toString().toInt();
                add(QStringLiteral("port"), tr("port must be a number from 1 to 65535"),
                    number >= 1 && number <= 65535 ? QString::number(number) : QString());
            }

            static const QStringList anyAddress { QString(), QStringLiteral("0.0.0.0"), QStringLiteral("::") };
            if (!anyAddress.contains(m_inbound.value(QStringLiteral("listen")).toString())) {
                add(QStringLiteral("listen"), tr("listen must be 0.0.0.0, XRay runs in a container"),
                    QStringLiteral("\"0.0.0.0\""));
            }

            static const QStringList sniffed { QStringLiteral("http"), QStringLiteral("tls"), QStringLiteral("quic"),
                                               QStringLiteral("fakedns"), QStringLiteral("fakedns+others") };
            const QJsonArray destOverride =
                    m_inbound.value(QStringLiteral("sniffing")).toObject().value(QStringLiteral("destOverride")).toArray();
            for (int k = 0; k < destOverride.size(); ++k) {
                if (!sniffed.contains(destOverride.at(k).toString())) {
                    add(QStringLiteral("sniffing.destOverride[%1]").arg(k),
                        tr("destOverride must be http, tls, quic or fakedns"));
                }
            }

            const QJsonObject settings = m_inbound.value(QStringLiteral("settings")).toObject();
            if (settings.value(QStringLiteral("decryption")).toString() != QLatin1String("none")) {
                add(QStringLiteral("settings.decryption"), tr("settings.decryption must be \"none\""),
                    QStringLiteral("\"none\""));
            }
            checkFallbacks(settings.value(QStringLiteral("fallbacks")).toArray());
            const QJsonArray clients = settings.value(QStringLiteral("clients")).toArray();
            checkClients(clients);

            const QString sp = QStringLiteral("streamSettings");
            if (!m_inbound.value(sp).isObject()) {
                add(sp, tr("streamSettings is required"));
                return;
            }
            const QJsonObject stream = m_inbound.value(sp).toObject();
            const QString network = stream.value(QStringLiteral("network")).toString(QStringLiteral("raw"));
            const QString security = stream.value(QStringLiteral("security")).toString();
            const QString networkPath = sp + QStringLiteral(".network");
            const QString securityPath = sp + QStringLiteral(".security");

            static const QStringList removedNetworks { QStringLiteral("http"), QStringLiteral("h2"),
                                                       QStringLiteral("h3"), QStringLiteral("quic") };
            const bool rawNetwork = network.compare(QLatin1String("raw"), Qt::CaseInsensitive) == 0
                    || network.compare(QLatin1String("tcp"), Qt::CaseInsensitive) == 0;
            const bool supportedNetwork =
                    rawNetwork || network == QLatin1String("xhttp") || network == QLatin1String("kcp");
            if (removedNetworks.contains(network)) {
                add(networkPath, tr("%1 transport was removed from XRay core, use xhttp").arg(network));
            } else if (!supportedNetwork) {
                add(networkPath, tr("network \"%1\" is not supported, use raw, xhttp or kcp").arg(network));
            }

            if (security == QLatin1String("xtls")) {
                add(securityPath, tr("security \"xtls\" was removed from XRay core, use tls or reality"));
            } else if (security.isEmpty() || security == QLatin1String("none")) {
                add(securityPath, tr("security none is not supported by XRay 26.10, use tls or reality"));
            } else if (security != QLatin1String("tls") && security != QLatin1String("reality")) {
                add(securityPath, tr("unknown security \"%1\", use tls or reality").arg(security));
            }
            if (security == QLatin1String("reality") && network == QLatin1String("kcp")) {
                add(securityPath, tr("Reality works only with RAW (TCP) and XHTTP transport"));
            }

            const bool vision = flowOf(clients, 0) == QLatin1String(visionFlow);
            if (vision && supportedNetwork && !rawNetwork) {
                add(networkPath, tr("xtls-rprx-vision works only with RAW (TCP) transport and TLS or Reality security"));
            }

            const bool knownSecurity = security == QLatin1String("tls") || security == QLatin1String("reality");
            const auto isChecked = [&](const QString &name, const QString &settingsKey) {
                return security == name || (!knownSecurity && stream.contains(settingsKey));
            };
            if (isChecked(QStringLiteral("reality"), QStringLiteral("realitySettings"))
                && hasSecuritySettings(stream, QStringLiteral("realitySettings"), QStringLiteral("Reality"))) {
                checkReality(stream.value(QStringLiteral("realitySettings")).toObject(),
                             sp + QStringLiteral(".realitySettings"));
            }
            if (isChecked(QStringLiteral("tls"), QStringLiteral("tlsSettings"))
                && hasSecuritySettings(stream, QStringLiteral("tlsSettings"), QStringLiteral("TLS"))) {
                checkTls(stream.value(QStringLiteral("tlsSettings")).toObject(), sp + QStringLiteral(".tlsSettings"),
                         vision);
            }
            if (stream.contains(QStringLiteral("xhttpSettings"))) {
                checkXhttp(stream.value(QStringLiteral("xhttpSettings")).toObject(),
                           sp + QStringLiteral(".xhttpSettings"), security);
            }
            if (stream.contains(QStringLiteral("kcpSettings"))) {
                checkKcp(stream.value(QStringLiteral("kcpSettings")).toObject(), sp + QStringLiteral(".kcpSettings"));
            }
            for (const QString &key : { QStringLiteral("rawSettings"), QStringLiteral("tcpSettings") }) {
                const QJsonObject raw = stream.value(key).toObject();
                const QString rawPath = sp + QLatin1Char('.') + key;
                const QString headerType =
                        raw.value(QStringLiteral("header")).toObject().value(QStringLiteral("type")).toString();
                if (!headerType.isEmpty() && headerType != QLatin1String("none")) {
                    add(rawPath + QStringLiteral(".header"), tr("header is not supported by the app"));
                }
                checkDisabled(raw, rawPath, QStringLiteral("acceptProxyProtocol"));
            }
            checkDisabled(stream.value(QStringLiteral("sockopt")).toObject(), sp + QStringLiteral(".sockopt"),
                          QStringLiteral("acceptProxyProtocol"));
        }

    private:
        static constexpr char visionFlow[] = "xtls-rprx-vision";

        static QString flowOf(const QJsonArray &clients, int index)
        {
            return clients.at(index).toObject().value(QStringLiteral("flow")).toString();
        }

        static QString quotedAuto()
        {
            return QStringLiteral("\"%1\"").arg(QLatin1String(amnezia::xrayInbound::autoValue));
        }

        static std::optional<amnezia::XrayInboundFix> renamed(const Place &place, const QString &key)
        {
            if (place.keyLength == 0) {
                return std::nullopt;
            }
            return amnezia::XrayInboundFix { place.keyOffset, place.keyLength, QStringLiteral("\"%1\"").arg(key) };
        }

        static QString typeMessage(amnezia::xrayInboundSchema::Type type)
        {
            using Type = amnezia::xrayInboundSchema::Type;
            switch (type) {
            case Type::String: return tr("%1 must be a string in double quotes");
            case Type::Bool: return tr("%1 must be true or false");
            case Type::Integer: return tr("%1 must be a whole number");
            case Type::Unsigned: return tr("%1 must be a whole number 0 or more");
            case Type::Object: return tr("%1 must be an object { … }");
            case Type::Array: return tr("%1 must be an array [ … ]");
            case Type::StringList: return tr("%1 must be a string or an array [ … ]");
            case Type::Any:
            case Type::Unsupported: break;
            }
            return {};
        }

        QJsonValue checkedValue(const QJsonValue &value, const QString &sourcePath, const QString &path,
                                const QString &schemaPath)
        {
            if (value.isObject()) {
                return checkedObject(value.toObject(), sourcePath, path, schemaPath);
            }
            if (value.isArray()) {
                return checkedArray(value.toArray(), sourcePath, path, schemaPath + QStringLiteral("[]"));
            }
            return value;
        }

        QJsonArray checkedArray(const QJsonArray &array, const QString &sourcePath, const QString &path,
                                const QString &schemaPath)
        {
            const bool holdsObjects = amnezia::xrayInboundSchema::keysAt(schemaPath) != nullptr;
            QJsonArray result;
            for (int k = 0; k < array.size(); ++k) {
                const QString index = QStringLiteral("[%1]").arg(k);
                const QString elementPath = path + index;
                m_places.insert(elementPath, m_sourcePlaces.value(sourcePath + index));
                if (holdsObjects && !array.at(k).isObject()) {
                    report(m_places.value(elementPath).line, tr("an object { … } was expected"));
                    m_rejected.insert(elementPath);
                    result.append(QJsonObject());
                    continue;
                }
                result.append(checkedValue(array.at(k), sourcePath + index, elementPath, schemaPath));
            }
            return result;
        }

        QJsonObject checkedObject(const QJsonObject &object, const QString &sourcePath, const QString &path,
                                  const QString &schemaPath)
        {
            namespace schema = amnezia::xrayInboundSchema;
            const schema::Keys *known = schema::keysAt(schemaPath);
            const auto childPath = [](const QString &parent, const QString &key) {
                return parent.isEmpty() ? key : parent + QLatin1Char('.') + key;
            };

            QJsonObject taken = object;
            QJsonObject result;
            for (auto it = object.begin(); it != object.end(); ++it) {
                const QString sourceKey = it.key();
                const QString sourceChild = childPath(sourcePath, sourceKey);
                const Place place = m_sourcePlaces.value(sourceChild);
                QString key = sourceKey;
                if (known && !known->contains(key)) {
                    static const QRegularExpression comment(QStringLiteral("^(?=_|\\$|#|//)[_$#/]+"));
                    const int prefixLength = comment.match(key).capturedLength();
                    if (prefixLength > 0 && !known->contains(key.mid(prefixLength))) {
                        continue;
                    }
                    m_misplaced.insert(sourceKey);
                    if (m_bracketsRepaired && schema::isKnownAnywhere(sourceKey)) {
                        m_incomplete.insert(path);
                        continue;
                    }
                    const schema::IntendedKey intended = schema::intendedKey(sourceKey, it.value(), schemaPath, taken);
                    key = intended.name;
                    if (key.isEmpty()) {
                        report(place.line, tr("unknown key \"%1\" at this level").arg(sourceKey));
                        m_incomplete.insert(path);
                        continue;
                    }
                    report(place.line, tr("unknown key \"%1\", did you mean \"%2\"?").arg(sourceKey, key),
                           intended.isOnlyMatch && !schema::isKnownAnywhere(sourceKey) ? renamed(place, key)
                                                                                       : std::nullopt);
                    taken.insert(key, it.value());
                }

                const QString child = childPath(path, key);
                m_places.insert(child, place);
                const schema::Key rule = known ? known->value(key) : schema::Key();
                if (it.value().isNull()) {
                    continue;
                }
                if (rule.type == schema::Type::Unsupported) {
                    if (it.value() != QJsonValue(QString())) {
                        const bool replaceable = known->contains(rule.replacement) && !taken.contains(rule.replacement);
                        report(place.line,
                               rule.replacement.isEmpty()
                                       ? tr("\"%1\" is not supported by the app").arg(key)
                                       : tr("\"%1\" is not supported, use \"%2\"").arg(key, rule.replacement),
                               replaceable ? renamed(place, rule.replacement) : std::nullopt);
                    }
                    continue;
                }
                if (!schema::matches(rule.type, it.value())) {
                    report(place.line, typeMessage(rule.type).arg(key));
                    m_rejected.insert(child);
                    continue;
                }
                result.insert(key, checkedValue(it.value(), sourceChild, child, childPath(schemaPath, key)));
            }
            return result;
        }

        void checkClients(const QJsonArray &clients)
        {
            const QString firstFlow = flowOf(clients, 0);
            for (int k = 0; k < clients.size(); ++k) {
                const QJsonObject client = clients.at(k).toObject();
                const QString cp = QStringLiteral("settings.clients[%1]").arg(k);
                if (!client.value(QStringLiteral("encryption")).toString().isEmpty()) {
                    add(cp + QStringLiteral(".encryption"), tr("clients must not have an encryption field"));
                }
                if (client.value(QStringLiteral("id")).toString() != QLatin1String(amnezia::xrayInbound::autoValue)) {
                    add(cp + QStringLiteral(".id"), tr("clients id must be \"@auto\", the app fills in client ids"),
                        quotedAuto());
                }
                const QString flow = flowOf(clients, k);
                const QString flowPath = cp + QStringLiteral(".flow");
                if (flow == QLatin1String("xtls-rprx-vision-udp443")) {
                    add(flowPath, tr("xtls-rprx-vision-udp443 is a client flow, the server takes xtls-rprx-vision"),
                        QStringLiteral("\"xtls-rprx-vision\""));
                } else if (!flow.isEmpty() && flow != QLatin1String(visionFlow)) {
                    add(flowPath, tr("unknown flow \"%1\"").arg(flow));
                } else if (!flow.isEmpty() && firstFlow.isEmpty() && !m_partial) {
                    add(flowPath, tr("all clients use the flow of the first client"));
                }
            }
        }

        void checkFallbacks(const QJsonArray &fallbacks)
        {
            static const QRegularExpression address(QStringLiteral(R"(^(\d+|[/@].+|.*:\d+)\z)"));
            for (int k = 0; k < fallbacks.size(); ++k) {
                const QJsonObject fallback = fallbacks.at(k).toObject();
                const QString fp = QStringLiteral("settings.fallbacks[%1]").arg(k);
                const QJsonValue dest = fallback.value(QStringLiteral("dest"));
                if (!dest.isDouble() && !address.match(dest.toString()).hasMatch()) {
                    add(fp + QStringLiteral(".dest"), tr("dest must be a port or an address with a port"));
                }
                const QString path = fallback.value(QStringLiteral("path")).toString();
                if (!path.isEmpty() && !path.startsWith(QLatin1Char('/'))) {
                    add(fp + QStringLiteral(".path"), tr("path must start with /"));
                }
                checkNumber(fallback, fp, QStringLiteral("xver"), 0, 2);
            }
        }

        bool hasSecuritySettings(const QJsonObject &stream, const QString &key, const QString &securityName)
        {
            if (stream.contains(key)) {
                return true;
            }
            const QString path = QStringLiteral("streamSettings.") + key;
            if (!isAbsenceExplained(QStringLiteral("streamSettings"), path)) {
                add(m_places.contains(path) ? path : QStringLiteral("streamSettings.security"),
                    tr("%1 is required for %2").arg(key, securityName));
            }
            return false;
        }

        void checkDisabled(const QJsonObject &parent, const QString &parentPath, const QString &key)
        {
            if (parent.value(key).toBool()) {
                add(parentPath + QLatin1Char('.') + key, tr("%1 must be false, clients would not connect").arg(key),
                    QStringLiteral("false"));
            }
        }

        void checkReality(const QJsonObject &reality, const QString &rp)
        {
            const QString target = QStringLiteral("target");
            const QString dest = QStringLiteral("dest");
            const bool hasTarget = m_places.contains(rp + QLatin1Char('.') + target);
            const bool hasDest = m_places.contains(rp + QLatin1Char('.') + dest);
            if (!hasTarget && !hasDest) {
                add(rp + QLatin1Char('.') + target, tr("realitySettings.target is required"));
            }
            const bool targetValid = !hasTarget || checkRealityTarget(reality, rp, target);
            const bool destValid = !hasDest || checkRealityTarget(reality, rp, dest);
            if (hasTarget && hasDest && targetValid && destValid && reality.value(target) != reality.value(dest)) {
                add(rp + QLatin1Char('.') + dest, tr("dest and target are different, keep one of them"));
            }

            const QJsonArray serverNames = reality.value(QStringLiteral("serverNames")).toArray();
            if (serverNames.isEmpty()) {
                add(rp + QStringLiteral(".serverNames"), tr("serverNames must not be empty"));
            }
            for (int k = 0; k < serverNames.size(); ++k) {
                const QString name = serverNames.at(k).toString();
                const QString namePath = rp + QStringLiteral(".serverNames[%1]").arg(k);
                if (isIpAddress(name)) {
                    add(namePath, tr("Reality needs a domain name in serverNames, not an IP address"));
                } else if (!isValidHost(name)) {
                    add(namePath, tr("serverNames: enter a valid domain name"));
                }
            }

            const QString autoValue = QString::fromLatin1(amnezia::xrayInbound::autoValue);
            if (reality.value(QStringLiteral("privateKey")).toString() != autoValue) {
                add(rp + QStringLiteral(".privateKey"),
                    tr("privateKey must be \"@auto\", clients get the key of the server"), quotedAuto());
            }
            const QJsonArray shortIds = reality.value(QStringLiteral("shortIds")).toArray();
            if (shortIds.isEmpty()) {
                add(rp + QStringLiteral(".shortIds"), tr("shortIds must not be empty"));
            }
            static const QRegularExpression hex(QStringLiteral("^([0-9a-fA-F]{2}){0,8}\\z"));
            for (int k = 0; k < shortIds.size(); ++k) {
                const QJsonValue id = shortIds.at(k);
                if (!id.isString() || (id.toString() != autoValue && !hex.match(id.toString()).hasMatch())) {
                    add(rp + QStringLiteral(".shortIds[%1]").arg(k),
                        tr("shortId must be hex, an even number of characters up to 16"));
                }
            }
            if (!shortIds.isEmpty() && !shortIds.contains(autoValue)) {
                add(rp + QStringLiteral(".shortIds[0]"),
                    tr("shortIds must contain \"@auto\", clients use the shortId of the server"));
            }

            checkNumber(reality, rp, QStringLiteral("xver"), 0, 2);
            static const QRegularExpression version(QStringLiteral(R"(^\d{1,3}(\.\d{1,3}){0,2}\z)"));
            for (const QString &key : { QStringLiteral("minClientVer"), QStringLiteral("maxClientVer") }) {
                const QString value = reality.value(key).toString();
                if (!value.isEmpty() && !version.match(value).hasMatch()) {
                    add(rp + QLatin1Char('.') + key, tr("%1 must look like 26.10.31").arg(key));
                }
            }
        }

        bool checkRealityTarget(const QJsonObject &reality, const QString &rp, const QString &key)
        {
            static const QRegularExpression pattern(QStringLiteral(R"(^(.*):(\d{1,5})\z)"));
            const QRegularExpressionMatch match = pattern.match(reality.value(key).toString());
            const int port = match.captured(2).toInt();
            if (match.hasMatch() && amnezia::isValidXraySite(match.captured(1)) && port >= 1 && port <= 65535) {
                return true;
            }
            add(rp + QLatin1Char('.') + key,
                tr("%1 must be a domain name with a port, like www.example.com:443").arg(key));
            return false;
        }

        void checkTls(const QJsonObject &tls, const QString &tp, bool vision)
        {
            const QString maxVersion = tls.value(QStringLiteral("maxVersion")).toString();
            if (vision && !maxVersion.isEmpty() && maxVersion != QLatin1String("1.3")) {
                add(tp + QStringLiteral(".maxVersion"), tr("xtls-rprx-vision needs TLS 1.3"), QStringLiteral("\"1.3\""));
            }
            if (!isValidHost(tls.value(QStringLiteral("serverName")).toString().trimmed(), true)) {
                add(tp + QStringLiteral(".serverName"), tr("serverName: enter a valid IP address or domain name"));
            }

            const QString alpnPath = tp + QStringLiteral(".alpn");
            const QJsonValue alpn = tls.value(QStringLiteral("alpn"));
            const QStringList alpnList =
                    alpn.toString().isEmpty() ? QStringList() : alpn.toString().split(QLatin1Char(','));
            const QJsonArray alpnValues = alpn.isString() ? QJsonArray::fromStringList(alpnList) : alpn.toArray();
            for (int k = 0; k < alpnValues.size(); ++k) {
                const QString entry = alpnValues.at(k).toString();
                if (entry != QLatin1String("h2") && entry != QLatin1String("http/1.1")) {
                    add(alpn.isString() ? alpnPath : alpnPath + QStringLiteral("[%1]").arg(k),
                        tr("alpn supports only h2 and http/1.1, got \"%1\"").arg(entry));
                }
            }

            const QJsonArray certificates = tls.value(QStringLiteral("certificates")).toArray();
            if (certificates.isEmpty()) {
                add(tp + QStringLiteral(".certificates"),
                    tr("certificates are required, keep \"@auto\" to use the server certificate"));
            }
            for (int k = 0; k < certificates.size(); ++k) {
                const QJsonObject certificate = certificates.at(k).toObject();
                for (const QString &key : { QStringLiteral("certificateFile"), QStringLiteral("keyFile") }) {
                    if (certificate.value(key).toString() != QLatin1String(amnezia::xrayInbound::autoValue)) {
                        add(tp + QStringLiteral(".certificates[%1].%2").arg(k).arg(key),
                            tr("%1 must be \"@auto\", clients trust only the server certificate").arg(key), quotedAuto());
                    }
                }
            }

            if (tls.value(QStringLiteral("allowInsecure")).toBool()) {
                add(tp + QStringLiteral(".allowInsecure"), tr("allowInsecure was removed from XRay core"));
            }
            checkDisabled(tls, tp, QStringLiteral("rejectUnknownSni"));
        }

        void checkOneOf(const QJsonObject &parent, const QString &parentPath, const QString &key,
                        const QStringList &allowed, const QString &message)
        {
            const QString value = parent.value(key).toString();
            if (!value.isEmpty() && !allowed.contains(value)) {
                add(parentPath + QLatin1Char('.') + key, message);
            }
        }

        void checkXhttp(const QJsonObject &x, const QString &xp, const QString &security)
        {
            const QString modePath = xp + QStringLiteral(".mode");
            const QString modeText = x.value(QStringLiteral("mode")).toString();
            const QString mode = modeText.isEmpty() ? QStringLiteral("auto") : modeText;
            static const QStringList modes { QStringLiteral("auto"), QStringLiteral("packet-up"),
                                             QStringLiteral("stream-up"), QStringLiteral("stream-one") };
            const bool modeKnown = modes.contains(mode) && !m_rejected.contains(modePath);
            if (!modeKnown) {
                add(modePath, tr("mode must be auto, packet-up, stream-up or stream-one"));
            }
            const QString host = x.value(QStringLiteral("host")).toString();
            if (!host.isEmpty() && !isValidHost(host)) {
                add(xp + QStringLiteral(".host"), tr("host: enter a valid IP address or domain name"));
            }
            const QString path = x.value(QStringLiteral("path")).toString();
            if (path != path.trimmed()) {
                add(xp + QStringLiteral(".path"), tr("path must not start or end with a space"));
            }
            const QJsonObject headers = x.value(QStringLiteral("headers")).toObject();
            for (auto it = headers.begin(); it != headers.end(); ++it) {
                if (it.key().compare(QLatin1String("host"), Qt::CaseInsensitive) == 0) {
                    add(xp + QStringLiteral(".headers.") + it.key(),
                        tr("headers must not contain Host, use the host field"));
                }
            }

            const QString method = x.value(QStringLiteral("uplinkHTTPMethod")).toString().toUpper();
            static const QStringList methods { QStringLiteral("POST"), QStringLiteral("PUT"), QStringLiteral("PATCH") };
            const bool packetUpOrUnknown = mode == QLatin1String("packet-up") || !modeKnown;
            if (!method.isEmpty() && !methods.contains(method) && !(method == QLatin1String("GET") && packetUpOrUnknown)) {
                add(xp + QStringLiteral(".uplinkHTTPMethod"),
                    tr("uplinkHTTPMethod must be POST, PUT or PATCH, GET works only with mode packet-up"));
            }

            const QString uplinkDataPlacement = x.value(QStringLiteral("uplinkDataPlacement")).toString();
            checkOneOf(x, xp, QStringLiteral("uplinkDataPlacement"),
                       { QStringLiteral("body"), QStringLiteral("auto"), QStringLiteral("header"),
                         QStringLiteral("cookie") },
                       tr("uplinkDataPlacement must be body, auto, header or cookie"));
            if ((uplinkDataPlacement == QLatin1String("header") || uplinkDataPlacement == QLatin1String("cookie"))
                && !packetUpOrUnknown) {
                add(xp + QStringLiteral(".uplinkDataPlacement"),
                    tr("uplinkDataPlacement %1 works only with mode packet-up").arg(uplinkDataPlacement));
            }

            for (const QString &key : { QStringLiteral("sessionIDPlacement"), QStringLiteral("seqPlacement") }) {
                checkOneOf(x, xp, key,
                           { QStringLiteral("path"), QStringLiteral("cookie"), QStringLiteral("header"),
                             QStringLiteral("query") },
                           tr("%1 must be path, cookie, header or query").arg(key));
            }

            static const QRegularExpression keyName(QStringLiteral(R"(^[A-Za-z0-9_-]*\z)"));
            for (const QString &key :
                 { QStringLiteral("sessionIDKey"), QStringLiteral("seqKey"), QStringLiteral("uplinkDataKey"),
                   QStringLiteral("xPaddingKey"), QStringLiteral("xPaddingHeader") }) {
                if (!keyName.match(x.value(key).toString()).hasMatch()) {
                    add(xp + QLatin1Char('.') + key,
                        tr("%1: use only Latin letters, digits, hyphen and underscore").arg(key));
                }
            }

            checkOneOf(x, xp, QStringLiteral("xPaddingPlacement"),
                       { QStringLiteral("cookie"), QStringLiteral("header"), QStringLiteral("query"),
                         QStringLiteral("queryInHeader") },
                       tr("xPaddingPlacement must be cookie, header, query or queryInHeader"));
            checkOneOf(x, xp, QStringLiteral("xPaddingMethod"),
                       { QStringLiteral("repeat-x"), QStringLiteral("tokenish") },
                       tr("xPaddingMethod must be repeat-x or tokenish"));

            const IntRange padding = checkRange(x, xp, QStringLiteral("xPaddingBytes"), false);
            if (padding.present && padding.valid && (padding.from == 0) != (padding.to == 0)) {
                add(xp + QStringLiteral(".xPaddingBytes"), tr("xPaddingBytes can be 0 only as 0-0"));
            }

            checkRange(x, xp, QStringLiteral("uplinkChunkSize"), true);
            checkRange(x, xp, QStringLiteral("sessionIDLength"), true);
            checkNumber(x, xp, QStringLiteral("scMaxBufferedPosts"), 0, 100000);
            checkNumber(x, xp, QStringLiteral("serverMaxHeaderBytes"), 0, int32Max);

            const bool packetUp = mode == QLatin1String("packet-up")
                    || (mode == QLatin1String("auto") && security != QLatin1String("reality"));
            const IntRange postBytes = checkRange(x, xp, QStringLiteral("scMaxEachPostBytes"), false);
            if (packetUp && postBytes.present && postBytes.valid) {
                const qint64 low = qMin(postBytes.from, postBytes.to);
                const qint64 high = qMax(postBytes.from, postBytes.to);
                if (low == 0 && high > 0) {
                    add(xp + QStringLiteral(".scMaxEachPostBytes"),
                        tr("scMaxEachPostBytes can start at 0 only when the upper bound is 0 too"));
                } else if (low > 0 && low < 1000) {
                    add(xp + QStringLiteral(".scMaxEachPostBytes"), tr("scMaxEachPostBytes: minimum is 1000"));
                }
            }
            checkRange(x, xp, QStringLiteral("scMinPostsIntervalMs"), true);
            const IntRange streamUpSecs = checkRange(x, xp, QStringLiteral("scStreamUpServerSecs"), true);
            if (mode == QLatin1String("stream-up") && streamUpSecs.present && streamUpSecs.valid
                && qMin(streamUpSecs.from, streamUpSecs.to) == 0 && qMax(streamUpSecs.from, streamUpSecs.to) > 0) {
                add(xp + QStringLiteral(".scStreamUpServerSecs"),
                    tr("scStreamUpServerSecs can start at 0 only when the upper bound is 0 too"));
            }
            if (mode == QLatin1String("stream-one") && x.contains(QStringLiteral("downloadSettings"))) {
                add(xp + QStringLiteral(".downloadSettings"), tr("downloadSettings does not work with mode stream-one"));
            }

            const QJsonObject xmux = x.value(QStringLiteral("xmux")).toObject();
            const QString mp = xp + QStringLiteral(".xmux");
            for (const QString &key : { QStringLiteral("cMaxReuseTimes"), QStringLiteral("hMaxRequestTimes"),
                                        QStringLiteral("hMaxReusableSecs") }) {
                checkRange(xmux, mp, key, true);
            }
            checkNumber(xmux, mp, QStringLiteral("hKeepAlivePeriod"), -int32Max, int32Max);
            const IntRange concurrency = checkRange(xmux, mp, QStringLiteral("maxConcurrency"), true);
            const IntRange connections = checkRange(xmux, mp, QStringLiteral("maxConnections"), true);
            const auto isLimited = [](const IntRange &range) { return range.valid && qMax(range.from, range.to) > 0; };
            if (isLimited(concurrency) && isLimited(connections)) {
                for (const QString &key : { QStringLiteral("maxConcurrency"), QStringLiteral("maxConnections") }) {
                    add(mp + QLatin1Char('.') + key, tr("xmux cannot set maxConnections and maxConcurrency together"));
                }
            }
        }

        IntRange checkRange(const QJsonObject &parent, const QString &parentPath, const QString &key, bool allowNegative)
        {
            const IntRange range = readRange(parent.value(key), allowNegative);
            if (!range.valid) {
                add(parentPath + QLatin1Char('.') + key,
                    allowNegative ? tr("%1 must be a whole number or a range like 10-20").arg(key)
                                  : tr("%1 must be a whole number 0 or more, or a range like 100-1000").arg(key));
            }
            return range;
        }

        qint64 checkNumber(const QJsonObject &parent, const QString &parentPath, const QString &key, qint64 low,
                           qint64 high)
        {
            if (!parent.contains(key)) {
                return -1;
            }
            if (!isWholeNumber(parent.value(key), low, high)) {
                add(parentPath + QLatin1Char('.') + key, tr("%1: allowed range is %2–%3").arg(key).arg(low).arg(high));
                return -1;
            }
            return parent.value(key).toInteger();
        }

        void checkKcp(const QJsonObject &k, const QString &kp)
        {
            checkNumber(k, kp, QStringLiteral("tti"), 10, 100);
            const qint64 mtu = checkNumber(k, kp, QStringLiteral("mtu"), 576, 1460);
            checkNumber(k, kp, QStringLiteral("uplinkCapacity"), 0, 4095);
            checkNumber(k, kp, QStringLiteral("downlinkCapacity"), 0, 4095);
            checkNumber(k, kp, QStringLiteral("cwndMultiplier"), 1, 5000);
            const qint64 mtuDefault = QString::fromLatin1(amnezia::protocols::xray::defaultMkcpMtu).toLongLong();
            const qint64 lowestWindow = k.contains(QStringLiteral("mtu")) ? qMax<qint64>(mtu, 0) : mtuDefault;
            checkNumber(k, kp, QStringLiteral("maxSendingWindow"), lowestWindow, int32Max);
        }

        QString closestKnownPath(QString path) const
        {
            static const QRegularExpression lastSegment(QStringLiteral("(\\.[^.\\[]+|\\[\\d+\\])$"));
            while (!path.isEmpty() && !m_places.contains(path)) {
                const QString parent = QString(path).remove(lastSegment);
                path = parent == path ? QString() : parent;
            }
            return path;
        }

        bool isAbsenceExplained(const QString &parent, const QString &path) const
        {
            if (m_partial || m_incomplete.contains(parent) || m_rejected.contains(parent)) {
                return true;
            }
            const QStringList missing = path.mid(parent.size()).split(QLatin1Char('.'), Qt::SkipEmptyParts);
            return std::any_of(missing.cbegin(), missing.cend(),
                               [this](const QString &key) { return m_misplaced.contains(key); });
        }

        void add(const QString &path, const QString &message, const QString &validValue = QString())
        {
            const QString known = closestKnownPath(path);
            if (m_rejected.contains(path) || (known != path && isAbsenceExplained(known, path))) {
                return;
            }
            const Place place = m_places.value(known);
            std::optional<amnezia::XrayInboundFix> fix;
            if (known == path && place.valueLength > 0 && !validValue.isEmpty()) {
                fix = { place.valueOffset, place.valueLength, validValue };
            }
            report(place.line, message, fix);
        }

        void report(int line, const QString &message, const std::optional<amnezia::XrayInboundFix> &fix = std::nullopt)
        {
            amnezia::XrayInboundIssue issue;
            issue.line = line;
            issue.message = message;
            issue.fix = fix;
            appendIssue(m_issues, issue);
        }

        const QHash<QString, Place> &m_sourcePlaces;
        QList<amnezia::XrayInboundIssue> &m_issues;
        const bool m_partial;
        const bool m_bracketsRepaired;
        QHash<QString, Place> m_places;
        QSet<QString> m_rejected;
        QSet<QString> m_incomplete;
        QSet<QString> m_misplaced;
        QJsonObject m_inbound;
    };

    using Repairs = QList<amnezia::XrayInboundFix>;

    std::optional<amnezia::XrayInboundFix> inOriginalText(std::optional<amnezia::XrayInboundFix> fix,
                                                          const Repairs &repairs)
    {
        for (auto repair = repairs.crbegin(); fix && repair != repairs.crend(); ++repair) {
            if (fix->offset >= repair->offset + repair->text.size()) {
                fix->offset += repair->length - repair->text.size();
            } else if (fix->offset + fix->length > repair->offset) {
                fix.reset();
            }
        }
        return fix;
    }

    int levelRank(amnezia::XrayInboundIssue::Level level)
    {
        return static_cast<int>(level);
    }

    QString levelName(amnezia::XrayInboundIssue::Level level)
    {
        switch (level) {
        case amnezia::XrayInboundIssue::Level::Error: return QStringLiteral("error");
        case amnezia::XrayInboundIssue::Level::Info: return QStringLiteral("info");
        }
        return {};
    }

    amnezia::XrayInboundValidation inspect(const QString &text)
    {
        using namespace amnezia;
        XrayInboundValidation result;

        constexpr int maxRepairs = 40;
        QString repairedText = text;
        QJsonValue root;
        QHash<QString, Place> places;
        Repairs repairs;
        while (true) {
            LineTrackingParser parser(repairedText, !repairs.isEmpty());
            root = parser.parse();
            places = parser.places();
            for (XrayInboundIssue error : parser.errors()) {
                error.fix = inOriginalText(error.fix, repairs);
                appendIssue(result.issues, error);
            }
            if (!parser.repair() || repairs.size() == maxRepairs) {
                break;
            }
            repairs.append(*parser.repair());
            repairedText = withFix(repairedText, repairs.last());
        }
        result.parsed = root.isObject() && result.issues.isEmpty();
        if (result.parsed) {
            result.inbound = root.toObject();
        }

        const QString inbounds = QStringLiteral("inbounds");
        if (!root.isObject()) {
            XrayInboundIssue issue;
            issue.line = places.value(QString()).line;
            issue.message = tr("the config must be a JSON object { … }");
            if (result.issues.isEmpty()) {
                result.issues.append(issue);
            }
        } else if (root.toObject().contains(inbounds)) {
            XrayInboundIssue issue;
            issue.line = places.value(inbounds).line;
            issue.message = tr("paste one inbound, not the whole server.json");
            result.issues.removeIf([&issue](const XrayInboundIssue &other) { return other.line == issue.line; });
            result.issues.append(issue);
        } else {
            const int parserIssues = result.issues.size();
            Rules(root.toObject(), places, result.issues, !repairs.isEmpty()).run();
            for (int k = parserIssues; k < result.issues.size(); ++k) {
                result.issues[k].fix = inOriginalText(result.issues.at(k).fix, repairs);
            }
        }
        std::stable_sort(result.issues.begin(), result.issues.end(),
                         [](const XrayInboundIssue &a, const XrayInboundIssue &b) {
                             return levelRank(a.level) != levelRank(b.level) ? levelRank(a.level) < levelRank(b.level)
                                                                             : a.line < b.line;
                         });
        return result;
    }

    bool isOffered(const amnezia::XrayInboundFix &fix, const QString &text, int issueCount)
    {
        const bool offered = fix.text.isEmpty() ? fix.length == 1 : fix.length > 0 || fix.text == QLatin1String(",");
        static const QRegularExpression bracket(QStringLiteral("[{}\\[\\]]"));
        const bool changesBrackets = (text.mid(fix.offset, fix.length) + fix.text).contains(bracket);
        return offered && (!changesBrackets || inspect(withFix(text, fix)).issues.size() < issueCount);
    }
}

namespace amnezia
{

    bool XrayInboundValidation::isValid() const
    {
        return parsed && firstError() == nullptr;
    }

    const XrayInboundIssue *XrayInboundValidation::firstError() const
    {
        for (const XrayInboundIssue &issue : issues) {
            if (issue.level == XrayInboundIssue::Level::Error) {
                return &issue;
            }
        }
        return nullptr;
    }

    XrayInboundValidation validateXrayInbound(const QString &text)
    {
        XrayInboundValidation result = inspect(text);
        for (XrayInboundIssue &issue : result.issues) {
            if (issue.fix && !isOffered(*issue.fix, text, result.issues.size())) {
                issue.fix.reset();
            }
        }

        QStringList summary;
        for (const XrayInboundIssue &issue : std::as_const(result.issues)) {
            summary << QStringLiteral("%1@%2:%3").arg(levelName(issue.level)).arg(issue.line).arg(issue.message);
        }
        logger.info() << "validate: valid" << (result.isValid() ? "yes" : "no") << "issues"
                      << QString::number(result.issues.size()) << summary.join(QStringLiteral(" | "));
        return result;
    }

    bool isValidXraySite(const QString &name)
    {
        return !isIpAddress(name) && isValidHost(name);
    }

    bool isValidXrayDomain(const QString &name)
    {
        return isValidHost(name, true);
    }

} // namespace amnezia
