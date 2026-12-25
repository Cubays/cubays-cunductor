#pragma once
#include <cstdio>

extern int checks, failures;
#define CHECK(x) (++checks, (x) ? 0 : (++failures, printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))

void songTests();
void audioTests();
void expressionTests();
void barsTests();
void chainTests();
void activeProjectTests();
void whatChangedTests();
void commandTests();
void marksTests();
void modulationTests();
void patternTests();
void pointingTests();
void pointingOldCoreTests();
