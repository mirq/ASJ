/* ASJ - pose ids shared by the physics (jumper.c) and the gfx (jumper_gfx.c) */
#ifndef _ASJ_JUMPER_POSE_H_
#define _ASJ_JUMPER_POSE_H_

typedef enum tJumperPoseId {
	POSE_STAND,
	POSE_CROUCH,
	POSE_TAKEOFF,
	POSE_FLIGHT,
	POSE_TELEMARK,
	POSE_TWO_FOOT,
	POSE_FALL,
	POSE_ABSORB,    // touchdown: knees deep, then rising
	POSE_SIT,       // on the start bench at the gate (user 2026-12-10)
	POSE_COUNT
} tJumperPoseId;

#endif // _ASJ_JUMPER_POSE_H_
