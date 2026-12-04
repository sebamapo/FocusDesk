#pragma once
#include "domain.h"
#include <QRegularExpression>
#include <QFileInfo>
inline QRegularExpression titleExpression(const focusdesk::TitleRule& rule){
    auto pattern=rule.mode=="wildcard"?QRegularExpression::wildcardToRegularExpression(rule.pattern,QRegularExpression::NonPathWildcardConversion):rule.pattern;
    // Bound PCRE work so a costly user pattern cannot stall the capture loop.
    return QRegularExpression("(*LIMIT_MATCH=10000)(*LIMIT_DEPTH=100)"+pattern,QRegularExpression::CaseInsensitiveOption);
}
inline bool titleExecutableMatches(const QString& rule,const QString& key){return rule.isEmpty()||rule.compare(key,Qt::CaseInsensitive)==0||rule.compare(QFileInfo(key).fileName(),Qt::CaseInsensitive)==0;}
