#include "Homing.h"

#include "Config.h"

#include "RE/M/MissileProjectile.h"

namespace EI::Homing
{
	void Steer(RE::MissileProjectile* a_orb, RE::MissileProjectile* a_missile, const InterceptConfig& a_cfg)
	{
		if (!a_orb || !a_missile) {
			return;
		}

		// Aim at where the missile will be, not where it is. Without this the orb
		// trails a fast crossing target and never closes inside the trigger radius.
		const auto orbPos = a_orb->GetPosition();
		const auto missilePos = a_missile->GetPosition();
		const auto separation = missilePos - orbPos;

		const float closingSpeed = a_cfg.interceptSpeed > 1.0f ? a_cfg.interceptSpeed : 1.0f;
		const float timeToImpact = separation.Length() / closingSpeed;
		const auto  aimPoint = missilePos + a_missile->velocity * timeToImpact;

		auto direction = aimPoint - orbPos;
		if (direction.Unitize() <= 0.0f) {
			return;
		}

		const auto desired = direction * a_cfg.interceptSpeed;
		a_orb->velocity = a_orb->velocity + (desired - a_orb->velocity) * a_cfg.homingStrength;
		a_orb->movementDirection = direction;
	}
}
