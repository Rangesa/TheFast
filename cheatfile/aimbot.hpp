#include <tchar.h>
#include <iostream>
#include <Windows.h>
#include "input/input_manager.hpp"
#include "global.h"
#include "mem.hpp"
#include <thread>

#include<array>
#include "AimAssist.hpp"

std::array<std::uint8_t, 256 * 2 / 8> key_state_bitmap;
std::array<std::uint8_t, 256 / 8> key_state_recent_bitmap;
bool is_key_down(std::uint8_t const vk) {
	return key_state_bitmap[(vk * 2 / 8)] & 1 << vk % 4 * 2;
}
void keydown_Loop(memory::IMemoryReader& memory) {
	while (applicationRunning.load(std::memory_order_acquire)) {
		auto prev_key_state_bitmap = key_state_bitmap;
		const auto result = memory.readKeyboardState();
		if (!result.ok()) {
			leftkey = 0;
			rightkey = 0;
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			continue;
		}
		key_state_bitmap = result.value;
		for (auto vk = 0u; vk < 256; ++vk) {
			if ((key_state_bitmap[(vk * 2 / 8)] & 1 << vk % 4 * 2) &&
				!(prev_key_state_bitmap[(vk * 2 / 8)] & 1 << vk % 4 * 2))
				key_state_recent_bitmap[vk / 8] |= 1 << vk % 8;
		}

		if (is_key_down(0x1)) {
			leftkey = 1;
		}
		else {
			leftkey = 0;

		}
		if (is_key_down(0x2)) {
			rightkey = 1;
		}
		else {
			rightkey = 0;
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
}
void MoveMouseTo(int targetX, int targetY, float speed) {


	int x1 = int(targetX - (screenWidth / 2));
	int y1 = int(targetY - (screenHeight / 2));
	aim_sensitive = 1.f + (speed / 100.f);
	x1 = x1 - int(float(x1) / aim_sensitive);
	y1 = y1 - int(float(y1) / aim_sensitive);
	(void)input::globalInput().moveRelative(x1, y1);

}

void Aimbot() {

	while (applicationRunning.load(std::memory_order_acquire)) {

		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		int targetii = -1;
		float DistanceToSight = 0;
		float MaxAimDistance = 100000;
		for (auto kk = 0; kk < allplayer.sum; kk++)
		{
			entitylist temp2 = allplayer;
			int i = temp2.i[kk];
			if ((static_cast<int>(distancess[i])) > AimAssist::i().disss->x) continue;
			DistanceToSight = sqrt(pow(head[i][1].x - ((float)screenWidth / 2), 2) + pow(head[i][1].y - ((float)screenHeight / 2), 2));
			if (drawed[i] == false)continue;
			if (DistanceToSight >= 0 && DistanceToSight < AimAssist::i().fov->x)
			{
				if (DistanceToSight < MaxAimDistance)
				{
					MaxAimDistance = DistanceToSight;
					if (head[i][1].x + head[i][1].y > screenWidth + screenHeight)
					{
						
					}
					else
					{
						targetii = i;
					}
				}

			}

		}

		if (rightkey == 1 && targetii != -1) {

			MoveMouseTo(head[targetii][1].x, head[targetii][1].y, AimAssist::i().reactTime->x);

		}
		



	}

}
