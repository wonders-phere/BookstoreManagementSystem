
#include <iostream>
#include <cassert>
#include "formatting.h"

int main()
{
    // Book title tests
    assert(
        Formatting::formatBookTitle("the art of programming")
        == "The Art of Programming"
    );

    assert(
        Formatting::formatBookTitle("THE LORD OF THE RINGS")
        == "THE LORD OF THE RINGS"
    );

    assert(
        Formatting::formatBookTitle("a tale of two cities")
        == "A Tale of Two Cities"
    );

    assert(
        Formatting::formatBookTitle("learning c++ for beginners")
        == "Learning C++ for Beginners"
    );

    assert(
        Formatting::formatBookTitle("the rise and fall of empires")
        == "The Rise and Fall of Empires"
    );

    // Author name tests
    assert(
        Formatting::formatAuthorName("robert c. martin")
        == "Robert C. Martin"
    );

    assert(
        Formatting::formatAuthorName("j.r.r. tolkien")
        == "J.R.R. Tolkien"
    );

    assert(
        Formatting::formatAuthorName("jean-paul sartre")
        == "Jean-Paul Sartre"
    );

    assert(
        Formatting::formatAuthorName("o'connor")
        == "O'Connor"
    );

    // Special word tests
    assert(
        Formatting::formatBookTitle("learning python and SQL")
        == "Learning Python and SQL"
    );

    assert(
        Formatting::formatAuthorName("steve jobs")
        == "Steve Jobs"
    );

    assert(
        Formatting::formatAuthorName("john mcdonald")
        == "John McDonald"
    );

    // Intentional mixed-case tests
    assert(
        Formatting::formatBookTitle("the iPhone guide")
        == "The iPhone Guide"
    );

    // Whitespace test
    assert(
        Formatting::formatBookTitle("  the   art   of   programming  ")
        == "The Art of Programming"
    );

    std::cout << "All formatting tests passed!\n";

    return 0;
}