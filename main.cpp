#include <iostream>
#include <iomanip>
#include <cmath>
#include <thread>
#include <chrono>
#include <string>
#include <algorithm>
#include <cstdlib>

#ifdef _WIN32
    #include <conio.h>
    #include <windows.h>
#else
    #include <termios.h>
    #include <unistd.h>
    #include <fcntl.h>

    int _kbhit() {
        struct termios oldt, newt;
        int ch, oldf;
        tcgetattr(STDIN_FILENO, &oldt);
        newt = oldt;
        newt.c_lflag &= ~(ICANON | ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newt);
        oldf = fcntl(STDIN_FILENO, F_GETFL, 0);
        fcntl(STDIN_FILENO, F_SETFL, oldf | O_NONBLOCK);
        ch = getchar();
        tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
        fcntl(STDIN_FILENO, F_SETFL, oldf);
        if (ch != EOF) {
            ungetc(ch, stdin);
            return 1;
        }
        return 0;
    }

    int _getch() {
        struct termios oldt, newt;
        int ch;
        tcgetattr(STDIN_FILENO, &oldt);
        newt = oldt;
        newt.c_lflag &= ~(ICANON | ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newt);
        ch = getchar();
        tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
        return ch;
    }
#endif

const double PI = 3.14159265358979323846;

enum class SensorType {
    INFRARED, // Infravörös (max 5.0 m)
    RADIO     // Rádióhullámos / Radar (max 15.0 m)
};

struct SimConfig {
    double refreshRateSec = 1.0;                 // Alapértelmezett 1s frissítési ráta
    SensorType sensorType = SensorType::RADIO;   // Alapértelmezett szenzor
    bool autoPilot = true;                       // Automatikus vezetés
    double arenaHalfSize = 20.0;                 // Pálya félmérete (méterben)
    double targetCruiseSpeed = 35.0;             // Automata utazósebesség (km/h)
    int cameraCount = 3;                         // Kamerák száma (2-4 között állítható)
};

struct Wheel {
    std::string name;
    double rpm = 0.0;
    double angleDeg = 0.0;
    double steeringDeg = 0.0;
};

struct Camera {
    int id;
    std::string name;
    double yaw = 0.0;
    double pitch = 0.0;
    bool movable = false;
};

struct CornerSensor {
    std::string name;
    double localX;
    double localZ;
    double mountAngle;
    double distance = 0.0;
    bool alert = false;
};

double measureRayToArena(double startX, double startZ, double worldAngleDeg, double maxRange, double arenaHalfSize) {
    double rad = worldAngleDeg * PI / 180.0;
    double dirX = std::sin(rad);
    double dirZ = std::cos(rad);
    double minT = maxRange;

    if (std::abs(dirX) > 1e-6) {
        double t1 = (arenaHalfSize - startX) / dirX;
        double t2 = (-arenaHalfSize - startX) / dirX;
        if (t1 > 0 && t1 < minT) minT = t1;
        if (t2 > 0 && t2 < minT) minT = t2;
    }

    if (std::abs(dirZ) > 1e-6) {
        double t3 = (arenaHalfSize - startZ) / dirZ;
        double t4 = (-arenaHalfSize - startZ) / dirZ;
        if (t3 > 0 && t3 < minT) minT = t3;
        if (t4 > 0 && t4 < minT) minT = t4;
    }

    return minT;
}

// Interaktív Setup Menü
void runSetupMenu(SimConfig& cfg) {
    std::cout << "\033[2J\033[H";
    std::cout << "====================================================================\n";
    std::cout << "               JARMU SZIMULACIO - SETUP BEALLITASOK                 \n";
    std::cout << "====================================================================\n\n";

    std::cout << "1. Frissitesi rata (Refresh rate) masodpercben [alap: 1.0]: ";
    double rRate;
    if (std::cin >> rRate && rRate >= 0.1 && rRate <= 10.0) {
        cfg.refreshRateSec = rRate;
    } else {
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        cfg.refreshRateSec = 1.0;
    }

    std::cout << "2. Sarok szenzorok tipusa (1 = Infravoros [5m], 2 = Radiohullamos [15m]): ";
    int sChoice;
    if (std::cin >> sChoice && (sChoice == 1 || sChoice == 2)) {
        cfg.sensorType = (sChoice == 1) ? SensorType::INFRARED : SensorType::RADIO;
    } else {
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        cfg.sensorType = SensorType::RADIO;
    }

    std::cout << "3. Vezetesi mod (1 = Automatikus robotpilota, 2 = Manualis WASD): ";
    int mChoice;
    if (std::cin >> mChoice && (mChoice == 1 || mChoice == 2)) {
        cfg.autoPilot = (mChoice == 1);
    } else {
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        cfg.autoPilot = true;
    }

    std::cout << "4. Aktiv kamerak szama (2 - 4) [alap: 3]: ";
    int cCount;
    if (std::cin >> cCount && cCount >= 2 && cCount <= 4) {
        cfg.cameraCount = cCount;
    } else {
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        cfg.cameraCount = 3;
    }

    std::cout << "5. Palya merete meterben (pl. 40 -> +-20m falak) [alap: 40]: ";
    double arenaFull;
    if (std::cin >> arenaFull && arenaFull >= 10.0 && arenaFull <= 500.0) {
        cfg.arenaHalfSize = arenaFull / 2.0;
    } else {
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        cfg.arenaHalfSize = 20.0;
    }

    std::cout << "\nBeallitasok mentve! Szimulacio inditasa...\n";
    std::this_thread::sleep_for(std::chrono::milliseconds(800));
    std::cout << "\033[2J";
}

int main() {
    SimConfig config;
    
    // Indításkor megnyílik a Setup menü
    runSetupMenu(config);

    int tickCount = 0;
    double posX = 0.0, posZ = 0.0;
    double carHeading = 0.0;
    double throttle = 0.0;
    double motorRPM = 800.0;
    double speedKmh = 0.0;
    double wheelRadius = 0.35;

    Wheel wheels[4] = {
        {"Bal Elso"},
        {"Jobb Elso"},
        {"Bal Hatso"},
        {"Jobb Hatso"}
    };

    Camera cameras[4] = {
        {1, "Elso Kamera (Mozgathato)", 0.0, 0.0, true},
        {2, "Hatso Koveto Kamera (Fix)", 180.0, -10.0, false},
        {3, "Felulnezeti Kamera (Fix)", 0.0, -90.0, false},
        {4, "Oldalso Tetokamera (Fix)", 90.0, -15.0, false}
    };
    int activeCam = 0;

    CornerSensor sensors[4] = {
        {"Bal-Elso Sarok ", -0.9,  1.8, -45.0},
        {"Jobb-Elso Sarok",  0.9,  1.8,  45.0},
        {"Bal-Hatso Sarok", -0.9, -1.8, -135.0},
        {"Jobb-Hatso Sarok", 0.9, -1.8,  135.0}
    };

    // Kamera pásztázás iránya automata módban
    double autoCamSweepDir = 1.0;
    bool running = true;

    while (running) {
        tickCount++;
        double dt = config.refreshRateSec;

        // 1. Szenzorok aktuális hatótávja
        double maxSensorRange = (config.sensorType == SensorType::INFRARED) ? 5.0 : 15.0;
        double alertThreshold = (config.sensorType == SensorType::INFRARED) ? 2.2 : 5.0;

        // 2. Automatikus vezetés (Robotpilóta) logika a szenzorok alapján
        std::string aiStatus = "MANUALIS VEZETES";
        if (config.autoPilot) {
            double flDist = sensors[0].distance; // Bal első szenzor
            double frDist = sensors[1].distance; // Jobb első szenzor

            if (tickCount == 1) {
                flDist = frDist = maxSensorRange;
            }

            if (flDist < alertThreshold || frDist < alertThreshold) {
                // Akadály észlelése: lassítás és kanyarodás a szabadabb irányba
                throttle = 20.0;
                if (flDist < frDist) {
                    wheels[0].steeringDeg = 30.0; // Jobbra kitérés
                    aiStatus = "AKADALY BALRA -> KITÉRÉS JOBBRA";
                } else {
                    wheels[0].steeringDeg = -30.0; // Balra kitérés
                    aiStatus = "AKADALY JOBBRA -> KITÉRÉS BALRA";
                }
            } else {
                // Szabad út: egyenes gyorsítás az utazósebességre
                throttle = 55.0;
                wheels[0].steeringDeg *= 0.5; // Kormány visszaállítása egyenesbe
                if (std::abs(wheels[0].steeringDeg) < 1.0) wheels[0].steeringDeg = 0.0;
                aiStatus = "UTAZASEBESSEG (SZABAD UT)";
            }
            wheels[1].steeringDeg = wheels[0].steeringDeg;

            // Automatikus első kamera pásztázás (ha az 1-es kamera aktív)
            if (activeCam == 0) {
                cameras[0].yaw += autoCamSweepDir * 15.0 * dt;
                if (cameras[0].yaw >= 45.0) autoCamSweepDir = -1.0;
                if (cameras[0].yaw <= -45.0) autoCamSweepDir = 1.0;
            }
        } else {
            // Manuális módban a gázpedál lassan visszaenged
            throttle *= 0.85;
            if (std::abs(throttle) < 1.0) throttle = 0.0;
        }

        // 3. Motor és fizika számítása
        double targetSpeed = (throttle / 100.0) * 65.0;
        speedKmh += (targetSpeed - speedKmh) * std::min(1.0, 0.4 * dt);
        if (std::abs(speedKmh) < 0.1) speedKmh = 0.0;

        motorRPM = 800.0 + (std::abs(speedKmh) / 65.0) * 5200.0;
        double speedMs = speedKmh / 3.6;

        if (std::abs(speedMs) > 0.01) {
            double turnRate = wheels[0].steeringDeg * (speedMs * 0.15);
            carHeading = std::fmod(carHeading + turnRate * dt, 360.0);
            if (carHeading < 0) carHeading += 360.0;
        }

        double radHeading = carHeading * PI / 180.0;
        posX += std::sin(radHeading) * speedMs * dt;
        posZ += std::cos(radHeading) * speedMs * dt;

        // Falak között tartás
        posX = std::max(-config.arenaHalfSize + 1.5, std::min(config.arenaHalfSize - 1.5, posX));
        posZ = std::max(-config.arenaHalfSize + 1.5, std::min(config.arenaHalfSize - 1.5, posZ));

        // 4. Kerekek forgása
        double wheelCircumference = 2.0 * PI * wheelRadius;
        double wheelRPS = speedMs / wheelCircumference;
        double wheelRPM = wheelRPS * 60.0;
        double deltaAngle = wheelRPS * 360.0 * dt;

        for (int i = 0; i < 4; i++) {
            wheels[i].rpm = wheelRPM;
            wheels[i].angleDeg = std::fmod(wheels[i].angleDeg + deltaAngle, 360.0);
            if (wheels[i].angleDeg < 0) wheels[i].angleDeg += 360.0;
        }

        // 5. Sarok szenzorok mérése az új pozícióból
        for (int i = 0; i < 4; i++) {
            double worldCornerX = posX + (sensors[i].localX * std::cos(radHeading) + sensors[i].localZ * std::sin(radHeading));
            double worldCornerZ = posZ + (-sensors[i].localX * std::sin(radHeading) + sensors[i].localZ * std::cos(radHeading));
            double sensorWorldAngle = carHeading + sensors[i].mountAngle;

            double measured = measureRayToArena(worldCornerX, worldCornerZ, sensorWorldAngle, maxSensorRange, config.arenaHalfSize);
            double noise = (config.sensorType == SensorType::INFRARED) 
                           ? ((std::rand() % 3 - 1) * 0.01) 
                           : ((std::rand() % 5 - 2) * 0.03);
            
            sensors[i].distance = std::max(0.05, std::min(maxSensorRange, measured + noise));
            sensors[i].alert = (sensors[i].distance <= alertThreshold);
        }

        // 6. Konzolos telemetria kirajzolása
        std::cout << "\033[H" << std::fixed << std::setprecision(2);
        std::cout << "=============================================================================\n";
        std::cout << "   AUTOMATA JARMU & SZENZOR SZIMULACIO [Refresh: " << dt << "s | Ciklus: #" << std::setw(4) << tickCount << "]\n";
        std::cout << "=============================================================================\n\n";

        std::cout << "[ RENDSZER & VEZETES ]\n";
        std::cout << "  Mod: " << (config.autoPilot ? "AUTOMATIKUS (" + aiStatus + ")" : "MANUALIS (WASD)") << "\n";
        std::cout << "  Gaz: " << std::setw(5) << throttle << "% | Motor: " << std::setw(6) << motorRPM 
                  << " RPM | Sebesseg: " << std::setw(5) << speedKmh << " km/h (" << speedMs << " m/s)\n";
        std::cout << "  Pozicio: X = " << std::setw(6) << posX << " m, Z = " << std::setw(6) << posZ 
                  << " m (Palya: +-" << config.arenaHalfSize << " m) | Irany: " << std::setw(5) << carHeading << " fok\n\n";

        std::cout << "[ 4 KEREK FORGASA ]\n";
        for (int i = 0; i < 4; i++) {
            char spinChars[4] = {'|', '/', '-', '\\'};
            int spinIdx = static_cast<int>(wheels[i].angleDeg / 45.0) % 4;
            std::cout << "  " << std::left << std::setw(10) << wheels[i].name << " [" << spinChars[spinIdx] << "] "
                      << "Szog: " << std::right << std::setw(6) << wheels[i].angleDeg << " fok | "
                      << "RPM: " << std::setw(6) << wheels[i].rpm << " | "
                      << "Kormany: " << std::setw(5) << wheels[i].steeringDeg << " fok\n";
        }
        std::cout << "\n";

        std::string sensorModeStr = (config.sensorType == SensorType::INFRARED) 
                                    ? "INFRAVOROS (Max: 5.0m)" 
                                    : "RADIOHULLAMOS / RADAR (Max: 15.0m)";
        std::cout << "[ 4 SAROK SZENZOR - " << sensorModeStr << " ]\n";
        for (int i = 0; i < 4; i++) {
            int bars = static_cast<int>((1.0 - (sensors[i].distance / maxSensorRange)) * 15.0);
            bars = std::max(0, std::min(15, bars));
            std::string barStr(bars, '#');
            barStr.append(15 - bars, '.');

            std::string status = sensors[i].alert ? " [!! KITÉRÉS / RIASZTÁS !!]" : " [OK]";
            std::cout << "  " << std::left << std::setw(16) << sensors[i].name 
                      << " (" << std::right << std::setw(4) << (int)sensors[i].mountAngle << " fok): "
                      << std::setw(5) << sensors[i].distance << " m  [" << barStr << "]" << status << "\n";
        }
        std::cout << "\n";

        std::cout << "[ KAMERA RENDSZER (" << config.cameraCount << " aktiv kamera) ]\n";
        std::cout << "  Aktiv: " << cameras[activeCam].id << ". " << cameras[activeCam].name 
                  << " | Oldalra (Yaw): " << cameras[activeCam].yaw << " fok | Fel/Le (Pitch): " << cameras[activeCam].pitch << " fok\n\n";

        std::cout << "-----------------------------------------------------------------------------\n";
        std::cout << "VEZERLES: [M] Setup Menu | [P] Auto/Manual Valto | [R] Szenzor Valto\n";
        std::cout << "MANUALIS: [W/S] Gaz/Fek  | [A/D] Kormany | [Space] Fek\n";
        std::cout << "KAMERA:   [1-" << config.cameraCount << "] Valto   | [I/K] Fel/Le | [J/L] Balra/Jobbra | [Q] Kilepes\n";
        std::cout << "=============================================================================\n";

        // 7. Várakozás a beállított frissítési ráta idejéig (50ms-os szeletekben a billentyűfigyeléshez)
        int slices = static_cast<int>((config.refreshRateSec * 1000.0) / 50.0);
        for (int step = 0; step < slices && running; step++) {
            if (_kbhit()) {
                char key = tolower(_getch());
                if (key == 'm') {
                    runSetupMenu(config);
                    if (activeCam >= config.cameraCount) activeCam = 0;
                    break; // Azonnal újrarajzolja a főképernyőt a Setup után
                } else if (key == 'p') {
                    config.autoPilot = !config.autoPilot;
                } else if (key == 'r') {
                    config.sensorType = (config.sensorType == SensorType::INFRARED) 
                                        ? SensorType::RADIO : SensorType::INFRARED;
                } else if (key >= '1' && key <= ('0' + config.cameraCount)) {
                    activeCam = key - '1';
                } else if (key == 'i' && cameras[activeCam].movable) {
                    cameras[activeCam].pitch = std::min(60.0, cameras[activeCam].pitch + 10.0);
                } else if (key == 'k' && cameras[activeCam].movable) {
                    cameras[activeCam].pitch = std::max(-45.0, cameras[activeCam].pitch - 10.0);
                } else if (key == 'j' && cameras[activeCam].movable) {
                    cameras[activeCam].yaw = std::max(-90.0, cameras[activeCam].yaw - 10.0);
                } else if (key == 'l' && cameras[activeCam].movable) {
                    cameras[activeCam].yaw = std::min(90.0, cameras[activeCam].yaw + 10.0);
                } else if (!config.autoPilot) {
                    if (key == 'w') throttle = std::min(100.0, throttle + 25.0);
                    if (key == 's') throttle = std::max(-100.0, throttle - 25.0);
                    if (key == ' ') { throttle = 0.0; speedKmh = 0.0; }
                    if (key == 'a') {
                        wheels[0].steeringDeg = std::max(-35.0, wheels[0].steeringDeg - 10.0);
                        wheels[1].steeringDeg = wheels[0].steeringDeg;
                    }
                    if (key == 'd') {
                        wheels[0].steeringDeg = std::min(35.0, wheels[0].steeringDeg + 10.0);
                        wheels[1].steeringDeg = wheels[0].steeringDeg;
                    }
                }
                if (key == 'q') running = false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    return 0;
}
