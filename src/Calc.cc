#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Calc.h"

namespace {

struct Parser
{
    const char *p;
    bool named;  /* functions and constants allowed */
    bool bad;
    int ops;     /* operators applied: "5" alone is not a sum */
    int depth;

    Parser(const char *text, bool names) : p(text), named(names), bad(false), ops(0), depth(0) {}

    void space() { while (*p == ' ' || *p == '\t') p++; }

    double expr()
    {
        double v = term();
        for (;;)
        {
            space();
            if (*p == '+') { p++; v += term(); ops++; }
            else if (*p == '-') { p++; v -= term(); ops++; }
            else return v;
        }
    }

    double term()
    {
        double v = unary();
        for (;;)
        {
            space();
            if (*p == '*' && p[1] != '*') { p++; v *= unary(); ops++; }
            else if (*p == '/' || *p == '%')
            {
                bool divide = *p++ == '/';
                double d = unary();
                if (d == 0) bad = true;
                else v = divide ? v / d : fmod(v, d);
                ops++;
            }
            else return v;
        }
    }

    /* -2^2 is -4, as in mathematics */
    double unary()
    {
        space();
        if (++depth > 100) { bad = true; depth--; return 0; }
        double v;
        if (*p == '-') { p++; v = -unary(); }
        else if (*p == '+') { p++; v = unary(); }
        else v = power();
        depth--;
        return v;
    }

    double power()
    {
        double base = primary();
        space();
        if (*p == '^' || (*p == '*' && p[1] == '*'))
        {
            p += *p == '^' ? 1 : 2;
            ops++;
            return pow(base, unary());
        }
        return base;
    }

    double primary()
    {
        space();
        if (++depth > 100) { bad = true; depth--; return 0; }
        double v = 0;
        if (*p == '(')
        {
            p++;
            v = expr();
            space();
            if (*p == ')') p++;
            else bad = true;
        }
        else if (isdigit((unsigned char)*p) || *p == '.' || *p == ',')
        {
            char buf[64];
            size_t n = 0;
            bool point = false;
            while (n < sizeof(buf) - 1 && (isdigit((unsigned char)*p) || ((*p == '.' || *p == ',') && !point)))
            {
                if (*p == '.' || *p == ',') point = true;
                buf[n++] = *p == ',' ? '.' : *p;
                p++;
            }
            buf[n] = 0;
            if (n == 1 && point) bad = true;
            v = strtod(buf, NULL);
        }
        else if (named && isalpha((unsigned char)*p))
        {
            std::string word;
            while (isalpha((unsigned char)*p)) word += (char)tolower((unsigned char)*p++);
            if (word == "pi") v = M_PI;
            else if (word == "e") v = M_E;
            else
            {
                space();
                if (*p != '(') { bad = true; depth--; return 0; }
                p++;
                double a = expr();
                space();
                if (*p == ')') p++;
                else bad = true;
                if (word == "sqrt") { if (a < 0) bad = true; else v = sqrt(a); }
                else if (word == "sin") v = sin(a);
                else if (word == "cos") v = cos(a);
                else if (word == "tan") v = tan(a);
                else if (word == "asin") v = asin(a);
                else if (word == "acos") v = acos(a);
                else if (word == "atan") v = atan(a);
                else if (word == "log") { if (a <= 0) bad = true; else v = log10(a); }
                else if (word == "ln") { if (a <= 0) bad = true; else v = log(a); }
                else if (word == "exp") v = exp(a);
                else if (word == "abs") v = fabs(a);
                else if (word == "floor") v = floor(a);
                else if (word == "ceil") v = ceil(a);
                else if (word == "round") v = floor(a + 0.5);
                else bad = true;
            }
        }
        else
            bad = true;
        depth--;
        return v;
    }
};

}

bool calculate(const std::string &text, std::string &result)
{
    size_t from = text.find_first_not_of(" \t"), to = text.find_last_not_of(" \t");
    if (from == std::string::npos) return false;
    std::string q = text.substr(from, to - from + 1);

    bool named = q[0] == '=';
    if (named) q.erase(0, 1);
    if (q.empty()) return false;
    if (!named)
        for (size_t i = 0; i < q.size(); i++)
            if (!strchr("0123456789.,+-*/^%() \t", q[i])) return false;

    Parser parser(q.c_str(), named);
    double v = parser.expr();
    parser.space();
    if (parser.bad || *parser.p || !isfinite(v)) return false;
    if (!named && parser.ops == 0) return false;

    char buf[64];
    if (v == 0) strcpy(buf, "0");
    else if (v == floor(v) && fabs(v) < 1e15) snprintf(buf, sizeof(buf), "%.0f", v);
    else snprintf(buf, sizeof(buf), "%.12g", v);
    result = buf;
    return true;
}
