#include "scene/camera.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace hr::scene {

glm::mat4 Camera::view() const { return glm::inverse(world); }

glm::mat4 Camera::projection(float aspect) const { return glm::perspective(fovY, aspect, nearZ, farZ); }

Camera Camera::lookAt(const glm::vec3& eye, const glm::vec3& target, const glm::vec3& up)
{
    Camera c;
    c.world = glm::inverse(glm::lookAt(eye, target, up));
    return c;
}

Camera Camera::fromNode(const glm::mat4& m)
{
    Camera c;
    const glm::vec3 z = glm::normalize(glm::vec3(m[2]));
    const glm::vec3 x = glm::normalize(glm::cross(glm::vec3(m[1]), z));
    const glm::vec3 y = glm::cross(z, x);
    c.world = glm::mat4(glm::vec4(x, 0), glm::vec4(y, 0), glm::vec4(z, 0), m[3]);
    return c;
}

Camera Camera::orbit(const glm::vec3& target, float yaw, float pitch, float distance)
{
    const glm::vec3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    return lookAt(target + dir * distance, target);
}

} // namespace hr::scene
