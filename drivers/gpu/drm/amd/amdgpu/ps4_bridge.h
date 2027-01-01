/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _AMDGPU_PS4_BRIDGE_H_
#define _AMDGPU_PS4_BRIDGE_H_

struct drm_connector;
struct drm_encoder;
struct drm_display_mode;
enum drm_connector_status;
enum drm_mode_status;

int mn86471a_bridge_register(struct drm_connector *, struct drm_encoder *);
void mn86471a_bridge_unregister(struct drm_encoder *);
int mn86471a_get_modes(struct drm_connector *);
enum drm_connector_status mn86471a_detect(struct drm_connector *, bool);
enum drm_mode_status mn86471a_mode_valid(struct drm_connector *, struct drm_display_mode *);
void mn86471a_legacy_mode_set(struct drm_encoder *,
    const struct drm_display_mode *, const struct drm_display_mode *);
void mn86471a_legacy_pre_enable(struct drm_encoder *);
void mn86471a_legacy_enable(struct drm_encoder *);
void mn86471a_legacy_disable(struct drm_encoder *, int);

#endif
