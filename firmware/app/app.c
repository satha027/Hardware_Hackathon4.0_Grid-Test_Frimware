/* GridTest application startup delegates hardware ownership to the platform. */
#include "app.h"
#include "gridtest_port.h"
void app_start(void)
{
    gridtest_port_run();
}
