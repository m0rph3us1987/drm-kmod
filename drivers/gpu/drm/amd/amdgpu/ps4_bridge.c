/*
 * Panasonic MN86471A DP->HDMI bridge driver (via PS4 Aeolia ICC interface)
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/systm.h>
#include <sys/time.h>
#include <dev/ps4/aeolia_pcie.h>

#include <drm/drm_bridge.h>
#include <drm/drm_connector.h>
#include <drm/drm_crtc.h>
#include <drm/drm_encoder.h>
#include <drm/drm_modes.h>
#include <drm/drm_edid.h>
#include <drm/drm_print.h>

#include "ps4_bridge.h"
#include "amdgpu.h"
#include "amdgpu_mode.h"
#include "amdgpu_atombios.h"
#include "atombios_dp.h"
#include "ObjectID.h"

#define CMD_READ	1, 1
#define CMD_WRITE	2, 2
#define CMD_MASK	2, 3
#define CMD_DELAY	3, 1
#define CMD_WAIT_SET	3, 2
#define CMD_WAIT_CLEAR	3, 3

#define TSYSCTRL 0x7005
# define TSYSCTRL_HDMI BIT(7)

#define TSRST 0x7006
# define TSRST_AVCSRST BIT(0)
# define TSRST_ENCSRST BIT(1)
# define TSRST_FIFOSRST BIT(2)
# define TSRST_CCSRST BIT(3)
# define TSRST_HDCPSRST BIT(4)
# define TSRST_AUDSRST BIT(6)
# define TSRST_VIFSRST BIT(7)

#define TMONREG 0x7008
# define TMONREG_HPD BIT(3)

#define TDPCMODE 0x7009


#define UPDCTRL 0x7011
# define UPDCTRL_ALLUPD BIT(7)
# define UPDCTRL_AVIIUPD BIT(6)
# define UPDCTRL_AUDIUPD BIT(5)
# define UPDCTRL_CLKUPD BIT(4)
# define UPDCTRL_HVSIUPD BIT(3)
# define UPDCTRL_VIFUPD BIT(2)
# define UPDCTRL_AUDUPD BIT(1)
# define UPDCTRL_CSCUPD BIT(0)


#define VINCNT 0x7040
# define VINCNT_VIF_FILEN BIT(6)

#define VMUTECNT 0x705f
# define VMUTECNT_CCVMUTE BIT(7)
# define VMUTECNT_DUMON BIT(6)
# define VMUTECNT_LINEWIDTH_80 (0<<4)
# define VMUTECNT_LINEWIDTH_90 (1<<4)
# define VMUTECNT_LINEWIDTH_180 (2<<4)
# define VMUTECNT_LINEWIDTH_360 (3<<4)
# define VMUTECNT_VMUTE_MUTE_ASYNC 1
# define VMUTECNT_VMUTE_MUTE_NORMAL 2
# define VMUTECNT_VMUTE_MUTE_RAMPA 4
# define VMUTECNT_VMUTE_MUTE_RAMPB 8
# define VMUTECNT_VMUTE_MUTE_COLORBAR_RGB 10
# define VMUTECNT_VMUTE_MUTE_TOGGLE 12
# define VMUTECNT_VMUTE_MUTE_COLORBAR_YCBCR 14

#define CSCMOD 0x70c0
#define C420SET 0x70c2
#define OUTWSET 0x70c3

#define PKTENA 0x7202

#define INFENA 0x7203
# define INFENA_AVIEN BIT(6)
# define INFENA_AUDIEN BIT(4)

#define AKESTA 0x7a84
# define AKESTA_BUSY BIT(0)

#define AKESRST 0x7a88

#define HDCPEN 0x7a8b
# define HDCPEN_NONE 0x00
# define HDCPEN_ENC_EN 0x03
# define HDCPEN_ENC_DIS 0x05

/* Liverpool DCE8 audio: amdgpu MMIO addresses use dword indices. */
#define PS4_DENTIST_DISPCLK_CNTL	0x124
#define PS4_DCCG_AUDIO_DTO_SOURCE	0x16b
# define PS4_DCCG_AUDIO_DTO_SEL		BIT(4)
#define PS4_DCE8_DCCG_AUDIO_DTO1_PHASE	0x16e
#define PS4_DCE8_DCCG_AUDIO_DTO1_MODULE	0x16f
#define PS4_AZ_F0_CODEC_ENDPOINT_INDEX	0x1780
#define PS4_AZ_F0_CODEC_ENDPOINT_DATA	0x1781
# define PS4_AZ_PIN_STRIDE		0x6
# define PS4_AZ_ENDPOINT_REG_WRITE_EN	BIT(8)
# define PS4_AZ_PIN_CHANNEL_SPEAKER	0x25
#  define PS4_AZ_HDMI_CONNECTION	BIT(16)
#  define PS4_AZ_DP_CONNECTION		BIT(17)
# define PS4_AZ_PIN_AUDIO_DESCRIPTOR0	0x28
# define PS4_AZ_PIN_RESPONSE_LIPSYNC	0x37
# define PS4_AZ_PIN_HOT_PLUG_CONTROL	0x54
#  define PS4_AZ_AUDIO_ENABLED		BIT(31)
# define PS4_AZ_PIN_CONFIG_DEFAULT	0x56
#define PS4_AZ_LVP_AUDIO_EN0		0x4d01
#define PS4_AZ_LVP_AUDIO_EN1		0x4d03

#define PS4_HDMI_AUDIO_PACKET_CONTROL	0x1c0e
# define PS4_HDMI_AUDIO_DELAY_EN(x)	(((x) & 3u) << 4)
# define PS4_HDMI_AUDIO_PACKETS_PER_LINE(x) (((x) & 0x1fu) << 16)
#define PS4_AFMT_AUDIO_PACKET_CONTROL2	0x1c17
# define PS4_AFMT_AUDIO_CHANNEL_ENABLE(x) (((x) & 0xffu) << 8)
#define PS4_AFMT_60958_0		0x1c41
# define PS4_AFMT_60958_CS_CHANNEL_L(x)	(((x) & 0xfu) << 20)
#define PS4_AFMT_60958_1		0x1c42
# define PS4_AFMT_60958_CS_CHANNEL_R(x)	(((x) & 0xfu) << 20)
#define PS4_AFMT_60958_2		0x1c48
#define PS4_AFMT_AUDIO_PACKET_CONTROL	0x1c4b
# define PS4_AFMT_AUDIO_SAMPLE_SEND	BIT(0)
# define PS4_AFMT_RESET_FIFO_WHEN_AUDIO_DIS BIT(11)
# define PS4_AFMT_60958_CS_UPDATE	BIT(26)
#define PS4_AFMT_INFOFRAME_CONTROL0	0x1c4d
# define PS4_AFMT_AUDIO_INFO_UPDATE	BIT(7)
#define PS4_AFMT_AUDIO_SRC_CONTROL	0x1c4f
#define PS4_DP_SEC_CNTL			0x1ca0
# define PS4_DP_SEC_STREAM_ENABLE	BIT(0)
# define PS4_DP_SEC_ASP_ENABLE		BIT(4)
# define PS4_DP_SEC_ATP_ENABLE		BIT(8)
# define PS4_DP_SEC_AIP_ENABLE		BIT(12)
#define PS4_DP_SEC_TIMESTAMP		0x1ca9
# define PS4_DP_SEC_TIMESTAMP_MODE(x)	(((x) & 3u) << 0)


struct i2c_cmd_hdr {
	u8 major;
	u8 length;
	u8 minor;
	u8 count;
} __packed;

struct i2c_cmdqueue {
	struct {
		u8 code;
		u16 length;
		u8 count;
		u8 cmdbuf[0x7ec];
	} __packed req;
	struct {
		u8 res1, res2;
		u8 unk1, unk2;
		u8 count;
		u8 databuf[0x7eb];
	} __packed reply;

	u8 *p;
	struct i2c_cmd_hdr *cmd;
};

struct mn86471a_bridge {
	struct drm_connector *connector;
	struct drm_encoder *encoder;
	struct drm_bridge bridge;
	struct i2c_cmdqueue cq;
	struct mutex mutex;
	struct callout watchdog_callout;
	struct timeval last_reenable;
	unsigned int watchdog_fastfails;
	bool watchdog_stop;

	int mode;
};

/* this should really be taken care of by the connector, but that is currently
 * contained/owned by amdgpu_connector so just use a global for now */
static struct mn86471a_bridge g_bridge;

static void cq_init(struct i2c_cmdqueue *q, u8 code)
{
	q->req.code = code;
	q->req.count = 0;
	q->p = q->req.cmdbuf;
	q->cmd = NULL;
}

static void cq_cmd(struct i2c_cmdqueue *q, u8 major, u8 minor)
{
	if (!q->cmd || q->cmd->major != major || q->cmd->minor != minor) {
		if (q->cmd)
			q->cmd->length = q->p - (u8 *)q->cmd;
		q->cmd = (struct i2c_cmd_hdr *)q->p;
		q->cmd->major = major;
		q->cmd->minor = minor;
		q->cmd->length = 0;
		q->cmd->count = 1;
		q->req.count += 1;
		q->p += sizeof(*q->cmd);
	} else {
		q->cmd->count += 1;
	}
}

static int cq_exec(struct i2c_cmdqueue *q)
{
	int res;

	if (!q->cmd)
		return 0;

	q->cmd->length = q->p - (u8 *)q->cmd;
	q->req.length = q->p - (u8 *)&q->req;
	
	res = apcie_icc_cmd(0x10, 0, &q->req, q->req.length,
		      &q->reply, sizeof(q->reply));
	
	if (res < 5) {
		DRM_ERROR("icc i2c commandqueue failed: %d\n", res);
		return -EIO;
	}
	if (q->reply.res1 != 0 || q->reply.res2) {
		DRM_ERROR("icc i2c commandqueue failed: %d, %d\n",
			  q->reply.res1, q->reply.res2);
		return -EIO;
	}

	return res;
}

static void cq_read(struct i2c_cmdqueue *q, u16 addr, u8 count)
{
	cq_cmd(q, CMD_READ);
	*q->p++ = count;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	*q->p++ = 0;
}

static void cq_writereg(struct i2c_cmdqueue *q, u16 addr, u8 data)
{
	cq_cmd(q, CMD_WRITE);
	*q->p++ = 1;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	*q->p++ = data;
}

#if 0
static void cq_write(struct i2c_cmdqueue *q, u16 addr, u8 *data, u8 count)
{
	cq_cmd(q, CMD_WRITE);
	*q->p++ = count;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	while (count--)
		*q->p++ = *data++;
}
#endif

static void cq_mask(struct i2c_cmdqueue *q, u16 addr, u8 value, u8 mask)
{
	cq_cmd(q, CMD_MASK);
	*q->p++ = 1;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	*q->p++ = value;
	*q->p++ = mask;
}

static void cq_delay(struct i2c_cmdqueue *q, u16 time)
{
	cq_cmd(q, CMD_DELAY);
	*q->p++ = 0;
	*q->p++ = time & 0xff;
	*q->p++ = time >> 8;
	*q->p++ = 0;
}

static void cq_icc_audio_ctrl(struct i2c_cmdqueue *q, u16 addr, u8 value)
{
	cq_cmd(q, 2, 1);
	*q->p++ = 1;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	*q->p++ = value;
}

static void cq_wait_set(struct i2c_cmdqueue *q, u16 addr, u8 mask)
{
	cq_cmd(q, CMD_WAIT_SET);
	*q->p++ = 0;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	*q->p++ = mask;
}

static void cq_wait_clear(struct i2c_cmdqueue *q, u16 addr, u8 mask)
{
	cq_cmd(q, CMD_WAIT_CLEAR);
	*q->p++ = 0;
	*q->p++ = addr >> 8;
	*q->p++ = addr & 0xff;
	*q->p++ = mask;
}

static inline struct mn86471a_bridge *
		bridge_to_mn86471a(struct drm_bridge *bridge)
{
	return container_of(bridge, struct mn86471a_bridge, bridge);
}

static void
ps4_az_wreg(struct amdgpu_device *adev, int pin, uint32_t reg, uint32_t val)
{
	uint32_t off = (uint32_t)pin * PS4_AZ_PIN_STRIDE;
	unsigned long flags;

	spin_lock_irqsave(&adev->audio_endpt_idx_lock, flags);
	WREG32(PS4_AZ_F0_CODEC_ENDPOINT_INDEX + off,
	    PS4_AZ_ENDPOINT_REG_WRITE_EN | (reg & 0xffu));
	WREG32(PS4_AZ_F0_CODEC_ENDPOINT_DATA + off, val);
	spin_unlock_irqrestore(&adev->audio_endpt_idx_lock, flags);
}

static uint32_t
ps4_decode_dfs_div(uint32_t div)
{
	if (div >= 8 && div < 64)
		return ((div - 8) * 25 + 200);
	if (div >= 64 && div < 96)
		return ((div - 64) * 50 + 1600);
	if (div >= 96 && div < 128)
		return ((div - 96) * 100 + 3200);
	return 0;
}

static void
ps4_dce8_audio_init(struct drm_encoder *encoder)
{
	struct amdgpu_device *adev = drm_to_adev(encoder->dev);
	struct amdgpu_crtc *amdgpu_crtc;
	uint32_t off = 0, crtc_id = 0;
	uint32_t dentist, raw_div, dfs_div, dto_mod, pkt_ctl;

	if (encoder->crtc) {
		amdgpu_crtc = to_amdgpu_crtc(encoder->crtc);
		off = amdgpu_crtc->crtc_offset;
		crtc_id = amdgpu_crtc->crtc_id;
	}

	WREG32(PS4_AZ_LVP_AUDIO_EN0, 1);
	WREG32(PS4_AZ_LVP_AUDIO_EN1, 1);

	ps4_az_wreg(adev, 0, PS4_AZ_PIN_CONFIG_DEFAULT, 0x185600f0u);
	ps4_az_wreg(adev, 0, PS4_AZ_PIN_CHANNEL_SPEAKER,
	    PS4_AZ_DP_CONNECTION | PS4_AZ_HDMI_CONNECTION | 0x05u);
	ps4_az_wreg(adev, 0, PS4_AZ_PIN_AUDIO_DESCRIPTOR0, 0x7f077f07u);
	ps4_az_wreg(adev, 0, PS4_AZ_PIN_RESPONSE_LIPSYNC, 0);
	ps4_az_wreg(adev, 0, PS4_AZ_PIN_HOT_PLUG_CONTROL, PS4_AZ_AUDIO_ENABLED);

	ps4_az_wreg(adev, 1, PS4_AZ_PIN_CONFIG_DEFAULT, 0x500000f0u);
	ps4_az_wreg(adev, 1, PS4_AZ_PIN_HOT_PLUG_CONTROL, 0);

	ps4_az_wreg(adev, 2, PS4_AZ_PIN_CONFIG_DEFAULT, 0x014510f0u);
	ps4_az_wreg(adev, 2, PS4_AZ_PIN_HOT_PLUG_CONTROL, PS4_AZ_AUDIO_ENABLED);

	dentist = RREG32(PS4_DENTIST_DISPCLK_CNTL);
	raw_div = (dentist >> 24) & 0x7fu;
	dfs_div = ps4_decode_dfs_div(raw_div);
	/*
	 * Liverpool's effective audio DTO source differs from the generic
	 * 3.6 GHz DCE8 fallback.  At divider 550, 580410 gives DP audio
	 * M/N = 4972/32768 on a 162 MHz link (48 kHz PCM); the generic
	 * value 654545 gave M = 4408 and audible crackle.
	 */
	dto_mod = dfs_div ? (uint32_t)(319225500ULL / dfs_div) : 580410u;

	WREG32(PS4_DCCG_AUDIO_DTO_SOURCE,
	    PS4_DCCG_AUDIO_DTO_SEL | (crtc_id & 0x7u));
	WREG32(PS4_DCE8_DCCG_AUDIO_DTO1_PHASE, 24000u);
	WREG32(PS4_DCE8_DCCG_AUDIO_DTO1_MODULE, dto_mod);

	WREG32(PS4_AFMT_AUDIO_SRC_CONTROL + off, 0);
	WREG32(PS4_AFMT_INFOFRAME_CONTROL0 + off, PS4_AFMT_AUDIO_INFO_UPDATE);
	WREG32(PS4_AFMT_60958_0 + off, PS4_AFMT_60958_CS_CHANNEL_L(1));
	WREG32(PS4_AFMT_60958_1 + off, PS4_AFMT_60958_CS_CHANNEL_R(2));
	WREG32(PS4_AFMT_60958_2 + off,
	    (3u << 0) | (4u << 4) | (5u << 8) |
	    (6u << 12) | (7u << 16) | (8u << 20));
	WREG32(PS4_AFMT_AUDIO_PACKET_CONTROL2 + off,
	    PS4_AFMT_AUDIO_CHANNEL_ENABLE(0xff));
	WREG32(PS4_HDMI_AUDIO_PACKET_CONTROL + off,
	    PS4_HDMI_AUDIO_DELAY_EN(1) | PS4_HDMI_AUDIO_PACKETS_PER_LINE(3));

	pkt_ctl = RREG32(PS4_AFMT_AUDIO_PACKET_CONTROL + off);
	pkt_ctl |= PS4_AFMT_RESET_FIFO_WHEN_AUDIO_DIS |
	    PS4_AFMT_60958_CS_UPDATE | PS4_AFMT_AUDIO_SAMPLE_SEND;
	WREG32(PS4_AFMT_AUDIO_PACKET_CONTROL + off, pkt_ctl);

	WREG32(PS4_DP_SEC_TIMESTAMP + off, PS4_DP_SEC_TIMESTAMP_MODE(1));
	WREG32(PS4_DP_SEC_CNTL + off,
	    PS4_DP_SEC_STREAM_ENABLE | PS4_DP_SEC_ASP_ENABLE |
	    PS4_DP_SEC_ATP_ENABLE | PS4_DP_SEC_AIP_ENABLE);

	DRM_INFO("PS4 DCE8 audio configured: CRTC%u DTO1=24000/%u DP_SEC=0x%08x\n",
	    crtc_id, dto_mod, RREG32(PS4_DP_SEC_CNTL + off));
}

static void
mn86471a_enable_audio(struct mn86471a_bridge *mn_bridge)
{
	cq_init(&mn_bridge->cq, 4);

	cq_writereg(&mn_bridge->cq, 0x70b3, 0x00);
	cq_writereg(&mn_bridge->cq, 0x70b7, 0x0b);
	cq_writereg(&mn_bridge->cq, 0x70b8, 0x24);
	cq_mask(&mn_bridge->cq, 0x70b9, 0x60, 0x60);
	cq_mask(&mn_bridge->cq, 0x70b6, 0x02, 0x0f);
	cq_mask(&mn_bridge->cq, 0x70ba, 0x40, 0x70);
	cq_mask(&mn_bridge->cq, 0x70b2, 0x20, 0xe0);
	cq_mask(&mn_bridge->cq, 0x7257, 0x00, 0xff);
	cq_mask(&mn_bridge->cq, 0x70b0, 0x01, 0x21);
	cq_mask(&mn_bridge->cq, 0x70ba, 0x00, 0x88);
	cq_mask(&mn_bridge->cq, 0x70b9, 0x01, 0x01);
	cq_icc_audio_ctrl(&mn_bridge->cq, 0x7ed8, 0x01);
	cq_mask(&mn_bridge->cq, 0x70b4, 0x00, 0x3e);
	cq_writereg(&mn_bridge->cq, 0x70b5, 0x79);
	cq_writereg(&mn_bridge->cq, 0x70ab, 0x00);
	cq_mask(&mn_bridge->cq, 0x70b6, 0x02, 0x3f);
	cq_mask(&mn_bridge->cq, 0x70b7, 0x0b, 0x0f);
	cq_writereg(&mn_bridge->cq, 0x70ac, 0x00);
	cq_writereg(&mn_bridge->cq, 0x70bd, 0x00);
	cq_writereg(&mn_bridge->cq, 0x7204, 0x10);
	cq_writereg(&mn_bridge->cq, UPDCTRL,
	    UPDCTRL_ALLUPD | UPDCTRL_AUDIUPD | UPDCTRL_AUDUPD);
	cq_wait_set(&mn_bridge->cq, 0x7096, 0x80);
	cq_writereg(&mn_bridge->cq, 0x7096, 0xff);
	cq_mask(&mn_bridge->cq, INFENA, INFENA_AUDIEN, INFENA_AUDIEN);
	cq_delay(&mn_bridge->cq, 0x1e);
	cq_writereg(&mn_bridge->cq, 0x70b1, 0xc0);
	cq_mask(&mn_bridge->cq, TSRST, TSRST_FIFOSRST, TSRST_FIFOSRST);
	cq_mask(&mn_bridge->cq, 0x70b1, 0x40, 0x40);

	if (cq_exec(&mn_bridge->cq) < 0)
		DRM_ERROR("MN86471A: enable audio failed\n");
}

static void mn86471a_mode_set(struct drm_bridge *bridge,
			      const struct drm_display_mode *mode,
			      const struct drm_display_mode *adjusted_mode)
{
	struct mn86471a_bridge *mn_bridge = bridge_to_mn86471a(bridge);
	
	/* This gets called before pre_enable/enable, so we just stash
	 * the vic ID for later */
	mn_bridge->mode = drm_match_cea_mode(adjusted_mode);
	DRM_INFO("mn86471a_mode_set: %dx%d@%d (ht=%d vt=%d) -> vic=%d\n",
	    adjusted_mode->hdisplay, adjusted_mode->vdisplay,
	    adjusted_mode->clock, adjusted_mode->htotal,
	    adjusted_mode->vtotal, mn_bridge->mode);
	if (!mn_bridge->mode && adjusted_mode->hdisplay == 1920 &&
	    adjusted_mode->vdisplay == 1080)
		mn_bridge->mode = 16;
	if (!mn_bridge->mode) {
		DRM_ERROR("attempted to set non-CEA mode\n");
	}
}

static void mn86471a_pre_enable(struct drm_bridge *bridge)
{
	struct mn86471a_bridge *mn_bridge = bridge_to_mn86471a(bridge);
	DRM_DEBUG_KMS("mn86471a_pre_enable\n");

	mutex_lock(&mn_bridge->mutex);
	cq_init(&mn_bridge->cq, 4);

#if 0
	/* No idea. DP stuff probably. This borks for some reason. Meh. */
	cq_writereg(&mn_bridge->cq, 0x7657,0xff);
	cq_writereg(&mn_bridge->cq, 0x76a5,0x80);
	cq_writereg(&mn_bridge->cq, 0x76a6,0x04);
	cq_writereg(&mn_bridge->cq, 0x7601,0x0a);
	cq_writereg(&mn_bridge->cq, 0x7602,0x84);
	cq_writereg(&mn_bridge->cq, 0x7603,0x00);
	cq_writereg(&mn_bridge->cq, 0x76a8,0x09);
	cq_writereg(&mn_bridge->cq, 0x76ae,0xd1);
	cq_writereg(&mn_bridge->cq, 0x76af,0x50);
	cq_writereg(&mn_bridge->cq, 0x76b0,0x70);
	cq_writereg(&mn_bridge->cq, 0x76b1,0xb0);
	cq_writereg(&mn_bridge->cq, 0x76b2,0xf0);
	cq_writereg(&mn_bridge->cq, 0x76db,0x00);
	cq_writereg(&mn_bridge->cq, 0x76dc,0x64);
	cq_writereg(&mn_bridge->cq, 0x76dd,0x22);
	cq_writereg(&mn_bridge->cq, 0x76e4,0x00);
	cq_writereg(&mn_bridge->cq, 0x76e6,0x1e); /* 0 for (DP?) scramble off */
	cq_writereg(&mn_bridge->cq, 0x7670,0xff);
	cq_writereg(&mn_bridge->cq, 0x7671,0xff);
	cq_writereg(&mn_bridge->cq, 0x7672,0xff);
	cq_writereg(&mn_bridge->cq, 0x7673,0xff);
	cq_writereg(&mn_bridge->cq, 0x7668,0xff);
	cq_writereg(&mn_bridge->cq, 0x7669,0xff);
	cq_writereg(&mn_bridge->cq, 0x766a,0xff);
	cq_writereg(&mn_bridge->cq, 0x766b,0xff);
	cq_writereg(&mn_bridge->cq, 0x7655,0x04);
	cq_writereg(&mn_bridge->cq, 0x7007,0xff);
	cq_writereg(&mn_bridge->cq, 0x7098,0xff);
	cq_writereg(&mn_bridge->cq, 0x7099,0x00);
	cq_writereg(&mn_bridge->cq, 0x709a,0x0f);
	cq_writereg(&mn_bridge->cq, 0x709b,0x00);
	cq_writereg(&mn_bridge->cq, 0x709c,0x50);
	cq_writereg(&mn_bridge->cq, 0x709d,0x00);
	cq_writereg(&mn_bridge->cq, 0x709e,0x00);
	cq_writereg(&mn_bridge->cq, 0x709f,0xd0);
	cq_writereg(&mn_bridge->cq, 0x7a9c,0x2e);
	cq_writereg(&mn_bridge->cq, 0x7021,0x04);
	cq_writereg(&mn_bridge->cq, 0x7028,0x00);
	cq_writereg(&mn_bridge->cq, 0x7030,0xa3);
	cq_writereg(&mn_bridge->cq, 0x7016,0x04);
#endif

	/* Disable InfoFrames */
	cq_writereg(&mn_bridge->cq, INFENA, 0x00);
	/* Reset HDCP */
	cq_writereg(&mn_bridge->cq, TSRST, TSRST_ENCSRST | TSRST_HDCPSRST);
	/* Disable HDCP flag */
	cq_writereg(&mn_bridge->cq, TSRST, HDCPEN_ENC_DIS);
	/* HDCP AKE reset */
	cq_writereg(&mn_bridge->cq, AKESRST, 0xff);
	/* Wait AKE busy */
	cq_wait_clear(&mn_bridge->cq, AKESTA, AKESTA_BUSY);
	
	if (cq_exec(&mn_bridge->cq) < 0) {
		DRM_ERROR("failed to run pre-enable sequence");
	}
	mutex_unlock(&mn_bridge->mutex);
}

static void mn86471a_enable(struct drm_bridge *bridge)
{
	struct mn86471a_bridge *mn_bridge = bridge_to_mn86471a(bridge);
	u8 dp[3];

	if (!mn_bridge->mode) {
		DRM_ERROR("mode not available\n");
		return;
	}

	DRM_DEBUG_KMS("mn86471a_enable (mode: %d)\n", mn_bridge->mode);
	
	/* Here come the dragons */

	mutex_lock(&mn_bridge->mutex);
	cq_init(&mn_bridge->cq, 4);
	/* Read DisplayPort status (?) */
	cq_read(&mn_bridge->cq, 0x76e1, 3);
	if (cq_exec(&mn_bridge->cq) < 11) {
		mutex_unlock(&mn_bridge->mutex);
		DRM_ERROR("could not read DP status");
		return;
	}
	memcpy(dp, &mn_bridge->cq.reply.databuf[3], 3);

	cq_init(&mn_bridge->cq, 4);

	/* Wait for DP lane status */
	cq_wait_set(&mn_bridge->cq, 0x761e, 0x77);
	cq_wait_set(&mn_bridge->cq, 0x761f, 0x77);
	/* Wait for ?? */
	cq_wait_set(&mn_bridge->cq, 0x7669, 0x01);

	cq_writereg(&mn_bridge->cq, 0x76d9, (dp[0] & 0x1f) | (dp[0] << 5));
	cq_writereg(&mn_bridge->cq, 0x76da, (dp[1] & 0x7c) | ((dp[0] >> 3) & 3) | ((dp[1] << 5) & 0x80));
	cq_writereg(&mn_bridge->cq, 0x76db, 0x80 | ((dp[1] >> 3) & 0xf));
	cq_writereg(&mn_bridge->cq, 0x76e4, 0x01);
	cq_writereg(&mn_bridge->cq, TSYSCTRL, TSYSCTRL_HDMI);
	cq_writereg(&mn_bridge->cq, VINCNT, VINCNT_VIF_FILEN);
	cq_writereg(&mn_bridge->cq, 0x7071, 0);
	cq_writereg(&mn_bridge->cq, 0x7062, mn_bridge->mode);
	cq_writereg(&mn_bridge->cq, 0x765a, 0);
	cq_writereg(&mn_bridge->cq, 0x7062, mn_bridge->mode | 0x80);
	cq_writereg(&mn_bridge->cq, 0x7215, 0x28); /* aspect */
	cq_writereg(&mn_bridge->cq, 0x7217, mn_bridge->mode);
	cq_writereg(&mn_bridge->cq, 0x7218, 0);
	cq_writereg(&mn_bridge->cq, CSCMOD, 0xdc);
	cq_writereg(&mn_bridge->cq, C420SET, 0xaa);
	cq_writereg(&mn_bridge->cq, TDPCMODE, 0x4a);
	cq_writereg(&mn_bridge->cq, OUTWSET, 0x00);
	cq_writereg(&mn_bridge->cq, 0x70c4, 0x08);
	cq_writereg(&mn_bridge->cq, 0x70c5, 0x08);
	cq_writereg(&mn_bridge->cq, 0x7096, 0xff);
	cq_writereg(&mn_bridge->cq, 0x7027, 0x00);
	cq_writereg(&mn_bridge->cq, 0x7020, 0x20);
	cq_writereg(&mn_bridge->cq, 0x700b, 0x01);
	cq_writereg(&mn_bridge->cq, PKTENA, 0x20);
	cq_writereg(&mn_bridge->cq, 0x7096, 0xff);
	cq_writereg(&mn_bridge->cq, INFENA, INFENA_AVIEN);
	cq_writereg(&mn_bridge->cq, UPDCTRL, UPDCTRL_ALLUPD | UPDCTRL_AVIIUPD |
					     UPDCTRL_CLKUPD | UPDCTRL_VIFUPD |
					     UPDCTRL_CSCUPD);
	cq_wait_set(&mn_bridge->cq, 0x7096, 0x80);

	cq_mask(&mn_bridge->cq, 0x7216, 0x00, 0x80);
	cq_writereg(&mn_bridge->cq, 0x7218, 0x00);

	cq_writereg(&mn_bridge->cq, 0x7096, 0xff);
	cq_writereg(&mn_bridge->cq, VMUTECNT, VMUTECNT_LINEWIDTH_90 | VMUTECNT_VMUTE_MUTE_NORMAL);
	cq_writereg(&mn_bridge->cq, 0x7016, 0x04);
	cq_writereg(&mn_bridge->cq, 0x7a88, 0xff);
	cq_writereg(&mn_bridge->cq, 0x7a83, 0x88);
	cq_writereg(&mn_bridge->cq, 0x7204, 0x40);
	
	cq_wait_set(&mn_bridge->cq, 0x7096, 0x80);
	
	cq_writereg(&mn_bridge->cq, 0x7006, 0x02);
	cq_writereg(&mn_bridge->cq, 0x7020, 0x21);
	cq_writereg(&mn_bridge->cq, 0x7a8b, 0x00);
	cq_writereg(&mn_bridge->cq, 0x7020, 0x21);

	cq_writereg(&mn_bridge->cq, VMUTECNT, VMUTECNT_LINEWIDTH_90);
	if (cq_exec(&mn_bridge->cq) < 0) {
		DRM_ERROR("Failed to configure bridge mode\n");
	} else {
		static const u16 addrs[] = {
			TMONREG, 0x700b, 0x7020, VMUTECNT,
			INFENA, 0x761e, 0x761f, 0x7669
		};
		u8 v[8] = {0};

		mn86471a_enable_audio(mn_bridge);
		for (int i = 0; i < 8; i++) {
			cq_init(&mn_bridge->cq, 4);
			cq_read(&mn_bridge->cq, addrs[i], 1);
			if (cq_exec(&mn_bridge->cq) >= 9)
				v[i] = mn_bridge->cq.reply.databuf[3];
		}
		DRM_INFO("mn86471a_enable: vic=%d dp=%02x/%02x/%02x "
		    "tmon=%02x 700b=%02x 7020=%02x vmute=%02x inf=%02x "
		    "761e=%02x 761f=%02x 7669=%02x\n",
		    mn_bridge->mode, dp[0], dp[1], dp[2],
		    v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
	}

	mutex_unlock(&mn_bridge->mutex);
}

static void mn86471a_disable(struct drm_bridge *bridge)
{
	struct mn86471a_bridge *mn_bridge = bridge_to_mn86471a(bridge);
	DRM_DEBUG_KMS("mn86471a_disable\n");

	mutex_lock(&mn_bridge->mutex);
	cq_init(&mn_bridge->cq, 4);
	cq_writereg(&mn_bridge->cq, VMUTECNT, VMUTECNT_LINEWIDTH_90 | VMUTECNT_VMUTE_MUTE_NORMAL);
	cq_writereg(&mn_bridge->cq, INFENA, 0x00);
	if (cq_exec(&mn_bridge->cq) < 0) {
		DRM_ERROR("Failed to disable bridge\n");
	}
	mutex_unlock(&mn_bridge->mutex);
}

static void mn86471a_post_disable(struct drm_bridge *bridge)
{
	/* struct mn86471a_bridge *mn_bridge = bridge_to_mn86471a(bridge); */
	DRM_DEBUG_KMS("mn86471a_post_disable\n");
}

/*
 * Read a set of bridge registers through the Aeolia ICC command queue.
 */
static void
mn86471a_read_regs(struct mn86471a_bridge *mn_bridge, const u16 *addrs,
    u8 *out, int count)
{
	int i;

	for (i = 0; i < count; i++) {
		out[i] = 0;
		cq_init(&mn_bridge->cq, 4);
		cq_read(&mn_bridge->cq, addrs[i], 1);
		if (cq_exec(&mn_bridge->cq) >= 9)
			out[i] = mn_bridge->cq.reply.databuf[3];
	}
}

/*
 * The PS4 system software ("Syscon") keeps its own HDMI configuration on the
 * MN86471A bridge and periodically re-asserts it: the TMDS output gets muted
 * (VMUTECNT mute bits) and the AVI InfoFrames get disabled again, which cuts
 * the monitor off even though the GPU keeps scanning out a valid frame.
 *
 * The PS4 framebuffer driver works around this with a 4 Hz watchdog that
 * re-runs the enable sequence when the bridge state drifts.  Do the same here
 * so that a KMS console (or X11) stays visible on the TV.
 */
static void
mn86471a_watchdog(void *arg)
{
	struct mn86471a_bridge *mn_bridge = arg;
	struct drm_encoder *encoder = mn_bridge->encoder;
	struct drm_crtc *crtc;
	struct drm_device *dev;
	static const u16 addrs[] = { TMONREG, 0x700b, 0x7020, VMUTECNT, INFENA };
	u8 v[5];
	bool drifted, any_enabled = false;
	struct timeval tv;

	if (mn_bridge->watchdog_stop)
		return;

	/*
	 * Only keep the output alive while a CRTC is actually driving it.
	 * Raptor tears down idle CRTCs independently of the one that drives
	 * the bridge, so check every CRTC of the device here.
	 */
	if (encoder != NULL) {
		dev = encoder->dev;
		drm_for_each_crtc(crtc, dev) {
			if (crtc->enabled) {
				any_enabled = true;
				break;
			}
		}
	}

	if (any_enabled) {
		mutex_lock(&mn_bridge->mutex);
		mn86471a_read_regs(mn_bridge, addrs, v, 5);
		mutex_unlock(&mn_bridge->mutex);

		/*
		 * The HPD bit of TMONREG toggles on its own, so it is not
		 * used as a drift criterion; only the state of the TMDS
		 * output itself matters.
		 */
		drifted = (v[1] != 0x01) || (v[2] != 0x21) ||
		    ((v[3] & 0x0f) != 0) ||
		    ((v[4] & (INFENA_AVIEN | INFENA_AUDIEN)) !=
		    (INFENA_AVIEN | INFENA_AUDIEN));

		/* Do not hammer the bridge: one retry per second is enough. */
		microtime(&tv);
		if (drifted && (tv.tv_sec != mn_bridge->last_reenable.tv_sec ||
		    tv.tv_usec - mn_bridge->last_reenable.tv_usec > 1000000)) {
			DRM_INFO("mn86471a_watchdog: bridge state drifted "
			    "(tmon=%02x 700b=%02x 7020=%02x vmute=%02x inf=%02x), "
			    "re-enabling HDMI\n",
			    v[0], v[1], v[2], v[3], v[4]);
			mn_bridge->last_reenable = tv;

			/*
			 * Fast path: the PS4 system software only mutes the
			 * TMDS output and clears the infoframes.  Restore
			 * just those - reprogramming the whole bridge
			 * resets the DP link and interrupts the scanout.
			 */
			mutex_lock(&mn_bridge->mutex);
			cq_init(&mn_bridge->cq, 4);
			cq_writereg(&mn_bridge->cq, VMUTECNT, VMUTECNT_LINEWIDTH_90);
			cq_writereg(&mn_bridge->cq, INFENA,
			    INFENA_AVIEN | INFENA_AUDIEN);
			cq_writereg(&mn_bridge->cq, 0x7020, 0x21);
			cq_exec(&mn_bridge->cq);
			mn86471a_enable_audio(mn_bridge);
			mutex_unlock(&mn_bridge->mutex);

			mn_bridge->watchdog_fastfails++;
			if (mn_bridge->watchdog_fastfails >= 8) {
				/* The fast path did not help: do a full
				 * re-enable of the bridge. */
				mn_bridge->watchdog_fastfails = 0;
				mn86471a_pre_enable(&mn_bridge->bridge);
				mn86471a_enable(&mn_bridge->bridge);
			}
		} else if (!drifted) {
			mn_bridge->watchdog_fastfails = 0;
		}
	}

	callout_reset(&mn_bridge->watchdog_callout, hz / 4,
	    mn86471a_watchdog, mn_bridge);
}

/* Hardcoded modes, since we don't really know how to do custom modes yet.
 * Other CEA modes *should* work (and are allowed if externally added) */

/* 16 - 1920x1080@60Hz */
static const struct drm_display_mode mode_1080p = {
	DRM_MODE("1920x1080", DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
		 148500, 1920, 2008,
		 2052, 2200, 0, 1080, 1084, 1089, 1125, 0,
		 DRM_MODE_FLAG_PHSYNC | DRM_MODE_FLAG_PVSYNC),
	.picture_aspect_ratio = HDMI_PICTURE_ASPECT_16_9
};

int mn86471a_get_modes(struct drm_connector *connector)
{
	struct drm_device *dev = connector->dev;
	struct drm_display_mode *newmode;
	DRM_DEBUG_KMS("mn86471a_get_modes\n");

	newmode = drm_mode_duplicate(dev, &mode_1080p);
	drm_mode_probed_add(connector, newmode);

	drm_connector_update_edid_property(connector, NULL);

	return 1;
}

enum drm_connector_status mn86471a_detect(struct drm_connector *connector,
		bool force)
{
	struct mn86471a_bridge *mn_bridge = &g_bridge;
	u8 reg;

	bool dpcd_ok;

	struct amdgpu_connector *amdgpu_connector = to_amdgpu_connector(connector);
	struct amdgpu_connector_atom_dig *amdgpu_dig_connector = amdgpu_connector->con_priv;

	amdgpu_dig_connector->dp_sink_type = CONNECTOR_OBJECT_ID_DISPLAYPORT;
	dpcd_ok = amdgpu_connector->ddc_bus != NULL &&
	    amdgpu_atombios_dp_get_dpcd(amdgpu_connector) == 0;
	DRM_INFO("mn86471a_detect: dpcd_ok=%d dpcd=%02x/%02x/%02x\n",
	    dpcd_ok, amdgpu_dig_connector->dpcd[0],
	    amdgpu_dig_connector->dpcd[1],
	    amdgpu_dig_connector->dpcd[2]);

	mutex_lock(&mn_bridge->mutex);
	cq_init(&mn_bridge->cq, 4);
	cq_read(&mn_bridge->cq, TMONREG, 1);
	if (cq_exec(&mn_bridge->cq) < 9) {
		mutex_unlock(&mn_bridge->mutex);
		DRM_ERROR("could not read TMONREG");
		return connector_status_disconnected;
	}
	reg = mn_bridge->cq.reply.databuf[3];
	{
		static const u16 addrs[] = { 0x700b, 0x7020, VMUTECNT, INFENA };
		u8 v[4] = {0};
		for (int i = 0; i < 4; i++) {
			cq_init(&mn_bridge->cq, 4);
			cq_read(&mn_bridge->cq, addrs[i], 1);
			if (cq_exec(&mn_bridge->cq) >= 9)
				v[i] = mn_bridge->cq.reply.databuf[3];
		}
		DRM_INFO("mn86471a_detect: TMONREG=0x%02x (HPD=%d) "
		    "700b=%02x 7020=%02x vmute=%02x inf=%02x\n",
		    reg, !!(reg & TMONREG_HPD), v[0], v[1], v[2], v[3]);
	}
	mutex_unlock(&mn_bridge->mutex);

	if (reg & TMONREG_HPD)
		return connector_status_connected;
	/*
	 * TMONREG_HPD toggles on its own on the PS4 MN86471A bridge. If the
	 * DP link responded, keep the fixed HDMI output connected so drmfb
	 * and Xorg still come up instead of losing the console.
	 */
	if (dpcd_ok) {
		DRM_INFO("mn86471a_detect: HPD=0 but DPCD ok, treating as connected\n");
		return connector_status_connected;
	}
	return connector_status_disconnected;
}

enum drm_mode_status mn86471a_mode_valid(struct drm_connector *connector,
				  struct drm_display_mode *mode)
{
	int vic = drm_match_cea_mode(mode);

	/* Allow anything that we can match up to a VIC (CEA modes) */
	if (!vic || vic != 16) {
		return MODE_BAD;
	}

	return MODE_OK;
}

static int mn86471a_bridge_attach(struct drm_bridge *bridge,
    enum drm_bridge_attach_flags flags)
{
	/* struct mn86471a_bridge *mn_bridge = bridge_to_mn86471a(bridge); */

	return 0;
}

static struct drm_bridge_funcs mn86471a_bridge_funcs = {
	.pre_enable = mn86471a_pre_enable,
	.enable = mn86471a_enable,
	.disable = mn86471a_disable,
	.post_disable = mn86471a_post_disable,
	.attach = mn86471a_bridge_attach,
	.mode_set = mn86471a_mode_set
};

/* Radeon uses the legacy modeset helpers, which do not run bridge callbacks. */
static bool
mn86471a_owns(struct drm_encoder *encoder)
{
	return (g_bridge.encoder != NULL && g_bridge.encoder == encoder);
}

void
mn86471a_legacy_mode_set(struct drm_encoder *encoder,
    const struct drm_display_mode *mode,
    const struct drm_display_mode *adjusted_mode)
{
	if (!mn86471a_owns(encoder))
		return;
	mn86471a_mode_set(&g_bridge.bridge, mode, adjusted_mode);
}

void
mn86471a_legacy_pre_enable(struct drm_encoder *encoder)
{
	if (!mn86471a_owns(encoder))
		return;
	mn86471a_pre_enable(&g_bridge.bridge);
}

void
mn86471a_legacy_enable(struct drm_encoder *encoder)
{
	if (!mn86471a_owns(encoder))
		return;
	ps4_dce8_audio_init(encoder);
	mn86471a_enable(&g_bridge.bridge);
}

void
mn86471a_legacy_disable(struct drm_encoder *encoder, int mode)
{
	struct drm_crtc *crtc;
	struct drm_device *dev;
	bool any_enabled = false;

	DRM_INFO("mn86471a_legacy_disable: encoder=%p bridge_enc=%p dpms=%d%s\n",
	    encoder, g_bridge.encoder, mode,
	    mn86471a_owns(encoder) ? "" : " (ignored)");
	if (!mn86471a_owns(encoder))
		return;

	/*
	 * Radeon tears down idle CRTCs independently of the CRTC that drives
	 * the bridge.  Muting the TMDS output here would kill the picture of
	 * a still active CRTC, so only mute when nothing is displaying.
	 */
	dev = encoder->dev;
	drm_for_each_crtc(crtc, dev) {
		if (crtc->enabled) {
			any_enabled = true;
			break;
		}
	}
	if (any_enabled) {
		DRM_INFO("mn86471a_legacy_disable: CRTC still enabled, keeping HDMI output\n");
		return;
	}

	mn86471a_disable(&g_bridge.bridge);
	mn86471a_post_disable(&g_bridge.bridge);
}

int mn86471a_bridge_register(struct drm_connector *connector,
			     struct drm_encoder *encoder)
{
	int ret;
	struct mn86471a_bridge *mn_bridge = &g_bridge;
	if (mn_bridge->encoder != NULL)
		return -EBUSY;
	mutex_init(&mn_bridge->mutex);
	mn_bridge->bridge.funcs = &mn86471a_bridge_funcs;
	ret = drm_bridge_attach(encoder, &mn_bridge->bridge, NULL, 0);
	if (ret) {
		DRM_ERROR("Failed to initialize bridge with drm\n");
		return -EINVAL;
	}
	mn_bridge->encoder = encoder;
	mn_bridge->connector = connector;

	/* Keep the TMDS output alive against the PS4 system software. */
	mn_bridge->watchdog_stop = false;
	callout_init(&mn_bridge->watchdog_callout, 0);
	callout_reset(&mn_bridge->watchdog_callout, hz / 4,
	    mn86471a_watchdog, mn_bridge);

	return 0;
}

void
mn86471a_bridge_unregister(struct drm_encoder *encoder)
{
	struct mn86471a_bridge *mn_bridge = &g_bridge;

	if (mn_bridge->encoder != encoder)
		return;
	mn_bridge->watchdog_stop = true;
	callout_drain(&mn_bridge->watchdog_callout);
	mn_bridge->encoder = NULL;
	mn_bridge->connector = NULL;
}


