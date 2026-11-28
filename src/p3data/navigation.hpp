#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "p3data/cpr.hpp"

namespace p3::data {

// Navegación por el mar: reproducción del objeto de navegación de
// Patrician3.exe (*0x6CBDC8) y de cómo calcula una ruta entre dos puntos del
// mapa (@fn 0x445D50). Ver docs/formats/navigation.md. @fn 0x444BA0: the object emptied at a load (NavData is
// loaded once, its routes by town in Sailing); @skip 0x444C10, @skip 0x444C90, @skip 0x448C40 (its destructor): its
// tables freed (heap memory only: the vectors here).

// Punto del mapa del mar en píxeles (las coordenadas de barcos y ciudades).
struct MapPoint {
	int16_t x = 0;
	int16_t y = 0;

	bool operator==(const MapPoint& o) const { return x == o.x && y == o.y; }
	bool operator!=(const MapPoint& o) const { return !(*this == o); }
};

// @fn 0x448D80 (the sea map's, for a ship's route drawn by 0x44B330): the route with its corners cut again by 0x446F20
// with its fifth argument 0 (a straight corner adds its first point too, so points come twice): the first point, each
// corner of three points in a row, the last point; a route of two points as it is. The caller asks for two or more.
std::vector<MapPoint> smooth_route(const std::vector<MapPoint>& route);

class NavData {
public:
	// Lee navdata/nav_matrix.dat (tierra y agua), nav_vec.dat (puntos de
	// navegación) y matrix_int.dat (distancia y siguiente punto entre ellos).
	static std::unique_ptr<NavData> load(const CprArchive& archive, std::string* error = nullptr);

	// Ruta de `start` a `end` como la calcula el juego: los dos puntos si se
	// ven, o el camino por los puntos de navegación con las esquinas recortadas.
	// Vacía si alguno de los dos no tiene agua cerca.
	std::vector<MapPoint> route(MapPoint start, MapPoint end) const;

	// @fn 0x445010 with three points or more (operation 0x0B, the sea map's route by points): each stretch between two
	// of the `count` points straight if they see each other, else through the navigation points; then the corners
	// of the whole route cut and the repeated points removed. False if a stretch's end has no water near: `failed`
	// is then that stretch's first point (the game writes it into the route of the matrix's element 6 · n).
	bool route_through(const MapPoint* points, size_t count, std::vector<MapPoint>& route, MapPoint& failed) const;

	// Visión directa entre dos celdas de la rejilla (@fn 0x4445A0); el juego recorre
	// la línea desde `b` hacia `a`.
	bool line_of_sight(MapPoint a, MapPoint b) const;

	// Celda de la rejilla de un punto del mapa, y al revés.
	static int16_t to_grid(int pixel);
	static int16_t to_pixel(int cell);

	int width() const { return width_; }
	int height() const { return height_; }
	// ¿Agua en la celda (x, y) de la rejilla? Sin mirar los límites (0x4474D0 los mira antes).
	bool is_water(int x, int y) const { return water(x, y); }
	// 0x448450: the nearest water to `cell` within `radius` (the cell changes); false if none.
	bool find_water(MapPoint& cell, int radius) const;

private:
	struct Candidate {
		int32_t distance;
		int16_t point;
	};

	bool water(int x, int y) const { return grid_[size_t(y * width_ + x)] == 0; }
	std::vector<Candidate> visible_points(MapPoint cell) const;
	void best_pair(MapPoint start, MapPoint end, int& from, int& to) const;
	uint32_t distance(int a, int b) const { return distance_[size_t(a) * points_.size() + size_t(b)]; }
	int next(int a, int b) const { return next_[size_t(a) * points_.size() + size_t(b)]; }

	int width_ = 0;
	int height_ = 0;
	std::vector<uint8_t> grid_;  // 0 = agua.
	std::vector<MapPoint> points_;  // En celdas de la rejilla.
	std::vector<uint32_t> distance_;  // En 16.16.
	std::vector<int16_t> next_;
};

}  // namespace p3::data
