// Render-space cameras. A camera looks down its local -Z with +Y up (GL convention); a Cine camera node
// (cpCamera / STARTCAM / CAMERA_REPLAY_OBJ) looks down its local +Z, which toRender() maps onto exactly that,
// so a converted node matrix is used as the camera matrix directly.
#pragma once

#include <glm/glm.hpp>

namespace hr::scene {

struct Camera {
    glm::mat4 world{1.0f}; // camera -> world (render space), orthonormal rotation
    float fovY = 1.0471976f; // 60 deg: retail cpCamera VMAX 0.5774 at ViewPlane DIST 1 (docs/re/levels.md)
    float nearZ = 0.1f, farZ = 1000.0f;

    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
    glm::vec3 position() const { return glm::vec3(world[3]); }
    glm::vec3 forward() const { return -glm::vec3(world[2]); }

    static Camera lookAt(const glm::vec3& eye, const glm::vec3& target, const glm::vec3& up = {0, 1, 0});
    // Converted Cine node matrix (scale/shear removed).
    static Camera fromNode(const glm::mat4& renderWorld);
    // Turntable / orbit around target (yaw about +Y, pitch up), e.g. the garage view.
    static Camera orbit(const glm::vec3& target, float yaw, float pitch, float distance);
};

} // namespace hr::scene
