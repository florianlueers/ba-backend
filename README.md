# FrEDDY-Webanwendung: Backend

Drogon-Backend zur Bachelorarbeit. Läuft zusammen mit dem [ba-frontend](https://github.com/florianlueers/ba-frontend) über Docker Compose.

## Installation

1. **Beide Repositories in denselben Oberordner klonen:**

   ```bash
   git clone https://github.com/florianlueers/ba-backend.git
   git clone https://github.com/florianlueers/ba-frontend.git
   ```

2. **`docker-compose.yml` aus dem Backend in den Oberordner verschieben:**

   ```bash
   mv ba-backend/docker-compose.yml .
   ```

   Die Ordnerstruktur sieht danach so aus:

   ```
   .
   ├── docker-compose.yml
   ├── ba-backend/
   └── ba-frontend/
   ```

3. **Container bauen und starten:**

   ```bash
   docker compose build
   docker compose up
   ```

4. **Fertig:** Das Frontend ist unter [http://localhost:3000](http://localhost:3000) erreichbar (Backend unter Port 8080).
