%option noyywrap nounput noinput

%{
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ast/ast.hpp"
#include "lexer/token.hpp"
#include "parser.tab.hpp"

namespace unilang {
    extern int g_lex_line;
    extern int g_lex_col;
    extern std::vector<TokenRecord>* g_tokens;
    extern std::vector<Diagnostic>* g_parse_errors;
}

using namespace unilang;

#define SET_LOC() \
    do { \
        yylloc.first_line = g_lex_line; \
        yylloc.first_column = g_lex_col; \
        yylloc.last_line = g_lex_line; \
        yylloc.last_column = g_lex_col + yyleng - 1; \
    } while (0)

#define EMIT_TOK(tok, type_name, cat_name) \
    do { \
        SET_LOC(); \
        if (g_tokens) { \
            g_tokens->push_back(TokenRecord{type_name, cat_name, std::string(yytext, yyleng), g_lex_line, g_lex_col}); \
        } \
        g_lex_col += yyleng; \
        return tok; \
    } while (0)

%}

%x EXPECT_UNIT
%x UNIT_MODE
%x BLOCK_COMMENT

DIGITS      [0-9]+
FLOAT_STD   [0-9]+\.[0-9]+([eE][+-]?[0-9]+)?
FLOAT_EXP   [0-9]+[eE][+-]?[0-9]+
UNIT_TAIL   <[a-zA-Z1(][a-zA-Z0-9*/^()\- \t]*>

%%

<INITIAL>[ \t\r]+          { g_lex_col += yyleng; }
<INITIAL>\n                { g_lex_line++; g_lex_col = 1; }

<INITIAL>"//"[^\n]*        { g_lex_col += yyleng; }
<INITIAL>"/*"              { g_lex_col += 2; BEGIN(BLOCK_COMMENT); }

<BLOCK_COMMENT>"*/"        { g_lex_col += 2; BEGIN(INITIAL); }
<BLOCK_COMMENT>\n          { g_lex_line++; g_lex_col = 1; }
<BLOCK_COMMENT>.           { g_lex_col++; }
<BLOCK_COMMENT><<EOF>>     {
    if (g_parse_errors) {
        g_parse_errors->push_back(Diagnostic{"lexer", "error", g_lex_line, g_lex_col,
            "Unterminated block comment", "Expected closing '*/' before end of file"});
    }
    BEGIN(INITIAL);
    return 0;
}

    /* Keywords */
<INITIAL>"struct"          { EMIT_TOK(TOK_STRUCT, "TOK_STRUCT", "KEYWORD"); }
<INITIAL>"func"            { EMIT_TOK(TOK_FUNC,   "TOK_FUNC",   "KEYWORD"); }
<INITIAL>"let"             { EMIT_TOK(TOK_LET,    "TOK_LET",    "KEYWORD"); }
<INITIAL>"void"            { EMIT_TOK(TOK_VOID,   "TOK_VOID",   "KEYWORD"); }
<INITIAL>"int"             { EMIT_TOK(TOK_INT,    "TOK_INT",    "KEYWORD"); }
<INITIAL>"bool"            { EMIT_TOK(TOK_BOOL,   "TOK_BOOL",   "KEYWORD"); }
<INITIAL>"float"/[ \t]*<   { BEGIN(EXPECT_UNIT); EMIT_TOK(TOK_FLOAT, "TOK_FLOAT", "KEYWORD"); }
<INITIAL>"float"           { EMIT_TOK(TOK_FLOAT,  "TOK_FLOAT",  "KEYWORD"); }
<INITIAL>"if"              { EMIT_TOK(TOK_IF,     "TOK_IF",     "KEYWORD"); }
<INITIAL>"else"            { EMIT_TOK(TOK_ELSE,   "TOK_ELSE",   "KEYWORD"); }
<INITIAL>"while"           { EMIT_TOK(TOK_WHILE,  "TOK_WHILE",  "KEYWORD"); }
<INITIAL>"for"             { EMIT_TOK(TOK_FOR,    "TOK_FOR",    "KEYWORD"); }
<INITIAL>"return"          { EMIT_TOK(TOK_RETURN, "TOK_RETURN", "KEYWORD"); }
<INITIAL>"true"            { yylval.bval = true;  EMIT_TOK(TOK_TRUE,  "TOK_BOOL_LIT", "LITERAL"); }
<INITIAL>"false"           { yylval.bval = false; EMIT_TOK(TOK_FALSE, "TOK_BOOL_LIT", "LITERAL"); }

    /* Numeric literals with immediate unit suffix, e.g. 150.0<km>, 10<s> */
<INITIAL>{FLOAT_STD}/{UNIT_TAIL} {
    yylval.fval = std::strtod(yytext, nullptr);
    BEGIN(EXPECT_UNIT);
    EMIT_TOK(TOK_FLOAT_LIT, "TOK_FLOAT_LIT", "LITERAL");
}
<INITIAL>{FLOAT_EXP}/{UNIT_TAIL} {
    yylval.fval = std::strtod(yytext, nullptr);
    BEGIN(EXPECT_UNIT);
    EMIT_TOK(TOK_FLOAT_LIT, "TOK_FLOAT_LIT", "LITERAL");
}
<INITIAL>{DIGITS}/{UNIT_TAIL} {
    yylval.ival = std::strtoll(yytext, nullptr, 10);
    BEGIN(EXPECT_UNIT);
    EMIT_TOK(TOK_INT_LIT, "TOK_INT_LIT", "LITERAL");
}

    /* Plain numeric literals */
<INITIAL>{FLOAT_STD} {
    yylval.fval = std::strtod(yytext, nullptr);
    EMIT_TOK(TOK_FLOAT_LIT, "TOK_FLOAT_LIT", "LITERAL");
}
<INITIAL>{FLOAT_EXP} {
    yylval.fval = std::strtod(yytext, nullptr);
    EMIT_TOK(TOK_FLOAT_LIT, "TOK_FLOAT_LIT", "LITERAL");
}
<INITIAL>{DIGITS} {
    yylval.ival = std::strtoll(yytext, nullptr, 10);
    EMIT_TOK(TOK_INT_LIT, "TOK_INT_LIT", "LITERAL");
}

    /* Identifiers */
<INITIAL>[a-zA-Z_][a-zA-Z0-9_]* {
    yylval.sval = new std::string(yytext, yyleng);
    EMIT_TOK(TOK_IDENT, "TOK_IDENT", "IDENT");
}

    /* Multi-character operators */
<INITIAL>"=="              { EMIT_TOK(TOK_EQ,  "TOK_EQ",  "OPERATOR"); }
<INITIAL>"!="              { EMIT_TOK(TOK_NEQ, "TOK_NEQ", "OPERATOR"); }
<INITIAL>"<="              { EMIT_TOK(TOK_LE,  "TOK_LE",  "OPERATOR"); }
<INITIAL>">="              { EMIT_TOK(TOK_GE,  "TOK_GE",  "OPERATOR"); }
<INITIAL>"&&"              { EMIT_TOK(TOK_AND, "TOK_AND", "OPERATOR"); }
<INITIAL>"||"              { EMIT_TOK(TOK_OR,  "TOK_OR",  "OPERATOR"); }

    /* Single-character operators and punctuation */
<INITIAL>"="               { EMIT_TOK(TOK_ASSIGN,   "TOK_ASSIGN",   "OPERATOR"); }
<INITIAL>"<"               { EMIT_TOK(TOK_LT,       "TOK_LT",       "OPERATOR"); }
<INITIAL>">"               { EMIT_TOK(TOK_GT,       "TOK_GT",       "OPERATOR"); }
<INITIAL>"+"               { EMIT_TOK(TOK_PLUS,     "TOK_PLUS",     "OPERATOR"); }
<INITIAL>"-"               { EMIT_TOK(TOK_MINUS,    "TOK_MINUS",    "OPERATOR"); }
<INITIAL>"*"               { EMIT_TOK(TOK_STAR,     "TOK_STAR",     "OPERATOR"); }
<INITIAL>"/"               { EMIT_TOK(TOK_SLASH,    "TOK_SLASH",    "OPERATOR"); }
<INITIAL>"%"               { EMIT_TOK(TOK_PERCENT,  "TOK_PERCENT",  "OPERATOR"); }
<INITIAL>"!"               { EMIT_TOK(TOK_NOT,      "TOK_NOT",      "OPERATOR"); }
<INITIAL>"."               { EMIT_TOK(TOK_DOT,      "TOK_DOT",      "PUNCT"); }
<INITIAL>","               { EMIT_TOK(TOK_COMMA,    "TOK_COMMA",    "PUNCT"); }
<INITIAL>";"               { EMIT_TOK(TOK_SEMI,     "TOK_SEMI",     "PUNCT"); }
<INITIAL>"("               { EMIT_TOK(TOK_LPAREN,   "TOK_LPAREN",   "PUNCT"); }
<INITIAL>")"               { EMIT_TOK(TOK_RPAREN,   "TOK_RPAREN",   "PUNCT"); }
<INITIAL>"{"               { EMIT_TOK(TOK_LBRACE,   "TOK_LBRACE",   "PUNCT"); }
<INITIAL>"}"               { EMIT_TOK(TOK_RBRACE,   "TOK_RBRACE",   "PUNCT"); }
<INITIAL>"["               { EMIT_TOK(TOK_LBRACKET, "TOK_LBRACKET", "PUNCT"); }
<INITIAL>"]"               { EMIT_TOK(TOK_RBRACKET, "TOK_RBRACKET", "PUNCT"); }

    /* Transition into unit bracket mode */
<EXPECT_UNIT>[ \t]+        { g_lex_col += yyleng; }
<EXPECT_UNIT>"<"           { BEGIN(UNIT_MODE); EMIT_TOK(TOK_UNIT_OPEN, "TOK_UNIT_OPEN", "UNIT"); }
<EXPECT_UNIT>.|\n          { yyless(0); BEGIN(INITIAL); }

    /* Inside <unit_expr> */
<UNIT_MODE>[ \t]+          { g_lex_col += yyleng; }
<UNIT_MODE>">"             { BEGIN(INITIAL); EMIT_TOK(TOK_UNIT_CLOSE, "TOK_UNIT_CLOSE", "UNIT"); }
<UNIT_MODE>"*"             { EMIT_TOK(TOK_STAR,   "TOK_UNIT_MUL", "UNIT"); }
<UNIT_MODE>"/"             { EMIT_TOK(TOK_SLASH,  "TOK_UNIT_DIV", "UNIT"); }
<UNIT_MODE>"^"             { EMIT_TOK(TOK_CARET,  "TOK_UNIT_POW", "UNIT"); }
<UNIT_MODE>"-"             { EMIT_TOK(TOK_MINUS,  "TOK_UNIT_NEG", "UNIT"); }
<UNIT_MODE>"("             { EMIT_TOK(TOK_LPAREN, "TOK_LPAREN",   "UNIT"); }
<UNIT_MODE>")"             { EMIT_TOK(TOK_RPAREN, "TOK_RPAREN",   "UNIT"); }
<UNIT_MODE>[0-9]+          {
    yylval.ival = std::strtoll(yytext, nullptr, 10);
    EMIT_TOK(TOK_INT_LIT, "TOK_UNIT_EXP", "UNIT");
}
<UNIT_MODE>[a-zA-Z][a-zA-Z0-9]* {
    yylval.sval = new std::string(yytext, yyleng);
    EMIT_TOK(TOK_UNIT_IDENT, "TOK_UNIT_IDENT", "UNIT");
}
<UNIT_MODE>\n              {
    if (g_parse_errors) {
        g_parse_errors->push_back(Diagnostic{"lexer", "error", g_lex_line, g_lex_col,
            "Unterminated unit annotation '<...>'", "Expected closing '>' on the same line"});
    }
    g_lex_line++;
    g_lex_col = 1;
    BEGIN(INITIAL);
}
<UNIT_MODE>.               {
    if (g_parse_errors) {
        g_parse_errors->push_back(Diagnostic{"lexer", "error", g_lex_line, g_lex_col,
            std::string("Unexpected character '") + yytext + "' in unit expression", ""});
    }
    g_lex_col++;
}

    /* Catch-all lexer error */
<INITIAL>.                 {
    if (g_parse_errors) {
        g_parse_errors->push_back(Diagnostic{"lexer", "error", g_lex_line, g_lex_col,
            std::string("Unexpected character '") + yytext + "'", ""});
    }
    g_lex_col++;
}

%%

namespace unilang {

void unilang_lexer_scan_string(const std::string& src) {
    BEGIN(INITIAL);
    yy_scan_bytes(src.data(), static_cast<int>(src.size()));
}

void unilang_lexer_cleanup() {
    if (YY_CURRENT_BUFFER) {
        yy_delete_buffer(YY_CURRENT_BUFFER);
    }
    BEGIN(INITIAL);
}

} // namespace unilang
