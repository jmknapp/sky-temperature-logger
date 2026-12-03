#pragma once

/* LSM6DS3TR-C wake-up on the Sense. A shake above about 0.25 g latches INT1.
 * imu_wake_take() reports that once and clears the latch. The microphone stays off.
 */
bool imu_wake_begin();
bool imu_wake_take();
