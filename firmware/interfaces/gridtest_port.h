/* Platform startup contract; the platform owns all peripheral and socket state. */
#ifndef GRIDTEST_PORT_H
#define GRIDTEST_PORT_H
/** @brief Initializes released direct probes, then runs read-only network service.
 * @pre Called exactly once from application startup in task context.
 * @note Creates a dedicated worker and returns; allocation failure is logged.
 * Worker owns initialization and all socket/probe access; CLI has a separate task.
 */
void gridtest_port_run(void);
#endif
