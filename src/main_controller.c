#include "controller.h"

#include <stdlib.h>

int main(void) {
    controller *c = NULL;

    if (controller_create(&c) != 0) {
        return EXIT_FAILURE;
    }

    int result = controller_run(c);

    controller_destroy(c);

    return result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}