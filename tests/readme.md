# Formatting Tests
This directory contains tests for the text formatting utilities used in the Bookstore Management System.

The tests verify that book titles and author names are formatted consistently before being stored or displayed by the application.

## Test Files

### `formatting_test.cpp`

Contains test cases for the formatting functions defined in `backend/src/formatting.h`.

The tests cover the following areas:

**1. Book Title Formatting**
- Proper capitalization of book titles.
- Preservation of fully uppercase titles.
- Correct handling of short connecting words.
- Special words and acronyms such as 'C++' and 'SQL'.

**2. Author Name Formatting**
- Proper capitalization of names.
- Names containing initials, such as 'J.R.R. Tolkien'.
- Hyphenated names, such as 'Jean-Paul Sartre'.
- Names containing apostrophes, such as "O'Connor".
- Special capitalization, such as 'McDonald'.

**3. Whitespace Handling**
- Removal of leading and trailing whitespace.
- Normalization of multiple spaces between words.

**4. Intentional Mixed-Case Formatting**
- Preservation of mixed-case words such as 'iPhone'.

## Prerequisites
- GCC/MinGW-w64 compiler.
- C++17 support.
- The `formatting.h` header file located in `backend/src/`.

No external libraries are required.

## How to Compile and Run the Tests
Open PowerShell in the `backend` directory.

### 1. Compile
Run:
g++ -std=c++17 tests/formatting_test.cpp -o tests/formatting_test.exe -Isrc

This compiles the test file and generates the executable `formatting_test.exe` inside the `tests` directory.

### 2. Run
Run:
.\tests\formatting_test.exe

### 3. Expected Output
If all test cases pass, the following message is displayed:

All formatting tests passed!

If an assertion fails, the program terminates and reports the line where the failure occurred.

## Notes

- These tests use C++'s built-in `assert()` mechanism.
- The tests are compiled independently of the main backend application.
- If the formatting functions are modified, these tests should be run again to verify that the expected formatting behaviour is maintained.