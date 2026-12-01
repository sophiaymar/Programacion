// =========================================================================
// LIBRERÍAS DEL SISTEMA
// =========================================================================
#include <WiFi.h>       // Nos permite conectar el ESP32 a la red Wi-Fi
#include <WebServer.h>  // Crea un servidor web local dentro del ESP32 para ver la interfaz
#include <time.h>       // Se usa para sincronizar y obtener la fecha y hora real desde internet (NTP)

// Definimos los pines físicos del ESP32 donde conectamos nuestros componentes
#define LED 12          // Pin de salida para el LED indicador de alerta
#define boton 32        // Pin de entrada para el botón de emergencia del paciente
#define BUZZER 22       // Pin de salida para la alarma sonora (buzzer)

// Definimos los estados lógicos según cómo armamos el circuito en la protoboard
// (En nuestro caso, al presionar entra voltaje HIGH y al soltar baja a LOW)
#define BOTON_PRESIONADO HIGH
#define BOTON_SUELTO     LOW

// Niveles lógicos para prender y apagar las alertas (lógica positiva)
#define NIVEL_ENCENDIDO HIGH
#define NIVEL_APAGADO   LOW

// Credenciales de la red Wi-Fi a la que se va a conectar el dispositivo
const char* ssid = "Totalplay-B8B0";
const char* password = "B8B0F0E8XdsG4BqP";

// Iniciamos el servidor web en el puerto 80 (el puerto estándar para HTTP)
WebServer server(80);

// Variables de control de estado del sistema
bool emergenciaActiva = false;               // Guarda si hay una alarma sonando en este momento
bool ultimoEstadoBotonEstable = BOTON_SUELTO; // Guarda el último estado confirmado del botón
bool ultimaLecturaCruda = BOTON_SUELTO;       // Guarda la lectura instantánea del pin (con posible ruido)

// Variables para el filtro antirrebote (debounce) por software
// Esto evita que una sola pulsación física se detecte como varias seguidas por el ruido mecánico
unsigned long ultimoCambio = 0;
const unsigned long debounce = 50; // Esperamos 50 milisegundos para confirmar que el toque es real

// Datos precargados del paciente asignado a este módulo
String paciente = "Lupita";
String idPaciente = "PX-001";

// Contador general de cuántas emergencias han ocurrido desde que se prendió el equipo
int emergencias = 0;

// Configuración del historial en memoria RAM
const int MAX_EVENTOS = 50; // Limitamos a 50 registros para no saturar la memoria del ESP32

// Creamos una estructura (un molde de datos) para guardar toda la info de cada emergencia junta
struct Emergencia {
  int numero;
  String paciente;
  String identificador;
  String fecha;
  String hora;
};

Emergencia historial[MAX_EVENTOS]; // Arreglo donde se van guardando los eventos
int totalEventos = 0;              // Cuántos eventos llevamos guardados en la tabla

// =========================================================================
// FUNCIONES DE FECHA Y HORA
// =========================================================================

// Obtiene la fecha actual sincronizada y la formatea como Día/Mes/Año
String obtenerFecha() {
  struct tm tiempo;

  // Intenta obtener la hora del reloj interno del ESP32 (espera máximo 1 segundo)
  if (!getLocalTime(&tiempo, 1000)) {
    return "Fecha no disponible"; // Por si no hubo internet al arrancar
  }

  char buffer[15];
  strftime(buffer, sizeof(buffer), "%d/%m/%Y", &tiempo); // Da el formato DD/MM/AAAA
  return String(buffer);
}

// Obtiene la hora actual y la formatea como Horas:Minutos:Segundos
String obtenerHora() {
  struct tm tiempo;

  if (!getLocalTime(&tiempo, 1000)) {
    return "Hora no disponible";
  }

  char buffer[15];
  strftime(buffer, sizeof(buffer), "%H:%M:%S", &tiempo); // Da el formato de 24 horas
  return String(buffer);
}

// =========================================================================
// CONTROL DE ALERTAS Y EMERGENCIA
// =========================================================================

// Esta función se ejecuta cuando el paciente presiona el botón para pedir ayuda
void activarEmergencia() {
  emergenciaActiva = true;
  digitalWrite(LED, NIVEL_ENCENDIDO);     // Prendemos el LED de alerta
  digitalWrite(BUZZER, NIVEL_ENCENDIDO);  // Activamos el sonido del buzzer

  emergencias++; // Aumentamos el contador total

  // Llenamos una ficha nueva con los datos del momento exacto de la emergencia
  Emergencia nueva;
  nueva.numero = emergencias;
  nueva.paciente = paciente;
  nueva.identificador = idPaciente;
  nueva.fecha = obtenerFecha();
  nueva.hora = obtenerHora();

  // Guardamos el registro en el historial
  if (totalEventos < MAX_EVENTOS) {
    historial[totalEventos] = nueva;
    totalEventos++;
  } else {
    // Si ya llegamos al límite de 50, recorremos todos los datos un lugar hacia atrás
    // para borrar el más viejo y meter el nuevo al final (cola FIFO)
    for (int i = 1; i < MAX_EVENTOS; i++) {
      historial[i - 1] = historial[i];
    }
    historial[MAX_EVENTOS - 1] = nueva;
  }

  // Imprimimos todo el reporte en el Monitor Serial para depuración y monitoreo técnico
  Serial.println();
  Serial.println("================================");
  Serial.println("     NUEVA EMERGENCIA BIOCARE");
  Serial.println("================================");
  Serial.print("Paciente: ");
  Serial.println(nueva.paciente);
  Serial.print("ID: ");
  Serial.println(nueva.identificador);
  Serial.print("Emergencia numero: ");
  Serial.println(nueva.numero);
  Serial.print("Fecha: ");
  Serial.println(nueva.fecha);
  Serial.print("Hora: ");
  Serial.println(nueva.hora);
  Serial.print("Total de emergencias: ");
  Serial.println(emergencias);
  Serial.println("Estado: EMERGENCIA ACTIVA");
  Serial.println("================================");
}

// Esta función apaga la alarma cuando el médico o enfermero atiende al paciente y vuelve a presionar el botón
void finalizarEmergencia() {
  emergenciaActiva = false;
  digitalWrite(LED, NIVEL_APAGADO);       // Apagamos el LED
  digitalWrite(BUZZER, NIVEL_APAGADO);    // Silenciamos el buzzer

  Serial.println();
  Serial.println("Emergencia finalizada");
  Serial.println("Sistema listo nuevamente");
}

// =========================================================================
// INTERFAZ WEB (FRONTEND EMBEDDED)
// =========================================================================

// Genera y envía la página web completa (HTML + CSS + JavaScript) al navegador que se conecte
void paginaPrincipal() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>BIOCARE</title>

<style>
/* Estilos visuales para darle apariencia de panel médico limpio */
* {
  box-sizing: border-box;
}
body {
  margin: 0;
  font-family: Arial, sans-serif;
  background: #f1f5f9;
  color: #263445;
}
header {
  background: #123b55;
  color: white;
  padding: 25px;
  text-align: center;
}
header h1 {
  margin: 0;
  font-size: 30px;
}
header p {
  color: #d7e8f2;
}
.contenedor {
  max-width: 850px;
  margin: 30px auto;
  padding: 15px;
}
.tarjeta {
  background: white;
  padding: 25px;
  border-radius: 15px;
  margin-bottom: 20px;
  box-shadow: 0 3px 12px #00000010;
}
/* Caja verde cuando todo está tranquilo */
.estado {
  text-align: center;
  padding: 25px;
  border-radius: 12px;
  background: #dcfce7;
  color: #166534;
  font-size: 21px;
  font-weight: bold;
}
/* Caja roja cuando se activa la emergencia */
.activo {
  background: #fee2e2;
  color: #b91c1c;
}
.estadisticas {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 15px;
}
.numero {
  font-size: 38px;
  font-weight: bold;
  color: #123b55;
}
table {
  width: 100%;
  border-collapse: collapse;
}
th, td {
  padding: 13px 8px;
  text-align: left;
  border-bottom: 1px solid #e5e7eb;
}
th {
  color: #123b55;
}
footer {
  text-align: center;
  color: #64748b;
  padding: 20px;
}
</style>
</head>

<body>

<header>
  <h1>BIOCARE</h1>
  <p>Sistema de monitoreo de emergencias</p>
</header>

<div class="contenedor">
  <!-- Tarjeta con datos del paciente y estado en tiempo real -->
  <div class="tarjeta">
    <h2>Paciente</h2>
    <h3>Lupita</h3>
    <p>Identificador: PX-001</p>

    <div id="estado" class="estado">
      Consultando sistema...
    </div>
  </div>

  <!-- Contadores rápidos -->
  <div class="estadisticas">
    <div class="tarjeta">
      <h3>Emergencias registradas</h3>
      <div class="numero" id="contador">0</div>
    </div>

    <div class="tarjeta">
      <h3>Pacientes registrados</h3>
      <div class="numero">1</div>
    </div>
  </div>

  <!-- Tabla donde se despliega el historial dinámico -->
  <div class="tarjeta">
    <h2>Historial de emergencias</h2>
    <table>
      <thead>
        <tr>
          <th>Número</th>
          <th>Paciente</th>
          <th>Fecha y hora</th>
        </tr>
      </thead>
      <tbody id="historial">
        <tr>
          <td colspan="3">Cargando historial...</td>
        </tr>
      </tbody>
    </table>
  </div>
</div>

<footer>
  BIOCARE | Sistema de asistencia biomédica
</footer>

<script>
// Este script se ejecuta en el navegador del usuario y pide datos al ESP32 cada segundo
// sin necesidad de recargar toda la página (tecnología AJAX / Fetch)
async function actualizarDatos() {
  try {
    const respuesta = await fetch('/api'); // Consulta la ruta /api del ESP32
    const datos = await respuesta.json();  // Convierte la respuesta JSON a un objeto JS

    const estado = document.getElementById('estado');

    // Cambia el texto y el color del recuadro según si hay emergencia o no
    if (datos.activo) {
      estado.innerHTML = '¡EMERGENCIA ACTIVA!';
      estado.className = 'estado activo';
    } else {
      estado.innerHTML = 'Sistema sin emergencia';
      estado.className = 'estado';
    }

    // Actualiza el número total de emergencias
    document.getElementById('contador').innerText = datos.emergencias;

    // Reconstruye las filas de la tabla del historial
    const tabla = document.getElementById('historial');

    if (datos.eventos.length === 0) {
      tabla.innerHTML = '<tr><td colspan="3">No hay emergencias registradas</td></tr>';
    } else {
      tabla.innerHTML = '';

      datos.eventos.forEach((evento, index) => {
        const fila = document.createElement('tr');

        [index + 1, 'Lupita', evento].forEach(texto => {
          const celda = document.createElement('td');
          celda.textContent = texto;
          fila.appendChild(celda);
        });

        tabla.appendChild(fila);
      });
    }
  } catch (error) {
    // Si se desconecta el ESP32 o se cae el Wi-Fi, avisa en pantalla
    document.getElementById('estado').innerText = 'Sin conexión con BIOCARE';
  }
}

actualizarDatos(); // Ejecuta la primera consulta al abrir la página
setInterval(actualizarDatos, 1000); // Repite la consulta cada 1000 ms (1 segundo)
</script>

</body>
</html>
)rawliteral";

  // Envía el código HTML al navegador con código HTTP 200 (OK)
  server.send(200, "text/html; charset=utf-8", html);
}

// =========================================================================
// API DE DATOS EN FORMATO JSON
// =========================================================================

// Esta ruta (/api) no envía diseño visual, solo envía los datos crudos en formato JSON
// para que la página web los lea rápido cada segundo
void enviarDatos() {
  String json = "{";

  json += "\"activo\":";
  json += (emergenciaActiva ? "true" : "false");

  json += ",\"emergencias\":";
  json += String(emergencias);

  json += ",\"eventos\":[";

  // Recorremos el arreglo del historial para armar una lista en JSON
  for (int i = 0; i < totalEventos; i++) {
    if (i > 0) {
      json += ",";
    }
    String evento = historial[i].fecha + " " + historial[i].hora;
    json += "\"";
    json += evento;
    json += "\"";
  }

  json += "]}";

  // Responde con el paquete JSON
  server.send(200, "application/json", json);
}

// =========================================================================
// CONEXIÓN WI-FI Y SINCRONIZACIÓN DE RELOJ
// =========================================================================

void conectarWiFi() {
  WiFi.begin(ssid, password); // Inicia el intento de conexión

  Serial.print("Conectando al WiFi");

  unsigned long inicio = millis();

  // Espera hasta conectarse, con un límite de tiempo (timeout) de 20 segundos
  // para que el sistema no se quede trabado si no hay red
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 20000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("WiFi conectado");
    Serial.print("Direccion IP: ");
    Serial.println(WiFi.localIP()); // Muestra la IP que debemos escribir en el navegador

    // Configura la zona horaria (-6 horas para México Centro) y los servidores NTP
    configTime(-6 * 3600, 0, "pool.ntp.org", "time.google.com");

    Serial.println("Sincronizando fecha y hora...");

    struct tm tiempo;

    // Espera hasta 10 segundos a que responda el servidor de hora
    if (getLocalTime(&tiempo, 10000)) {
      Serial.println("Fecha y hora sincronizadas");
      Serial.println(obtenerFecha());
      Serial.println(obtenerHora());
    } else {
      Serial.println("No se pudo sincronizar la hora");
    }
  } else {
    Serial.println();
    Serial.println("No se pudo conectar al WiFi");
  }
}

// =========================================================================
// SETUP (CONFIGURACIÓN INICIAL - SE EJECUTA UNA SOLA VEZ AL PRENDER)
// =========================================================================

void setup() {
  Serial.begin(115200); // Inicia la comunicación con la computadora a 115200 baudios

  // Configuramos el modo de trabajo de cada pin
  pinMode(LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(boton, INPUT_PULLUP);

  // Nos aseguramos de que el sistema arranque apagado y sin falsas alarmas
  emergenciaActiva = false;
  digitalWrite(LED, NIVEL_APAGADO);
  digitalWrite(BUZZER, NIVEL_APAGADO);

  delay(500); // Pequeña pausa para estabilizar los voltajes al encender

  // Leemos el estado inicial del botón
  ultimoEstadoBotonEstable = digitalRead(boton);
  ultimaLecturaCruda = ultimoEstadoBotonEstable;

  Serial.println();
  Serial.println("================================");
  Serial.println("       SISTEMA BIOCARE");
  Serial.println("================================");
  Serial.print("Paciente: ");
  Serial.println(paciente);
  Serial.print("Identificador: ");
  Serial.println(idPaciente);

  // Conectamos a internet y sincronizamos el reloj
  conectarWiFi();

  // Definimos las rutas de nuestro servidor web:
  server.on("/", paginaPrincipal); // Si entran a la raíz (ej. 192.168.1.50/), muestra la página
  server.on("/api", enviarDatos);  // Si entran a /api, devuelve los datos en JSON

  server.begin(); // Arranca el servidor web

  Serial.println();
  Serial.println("Servidor BIOCARE iniciado");
  Serial.println("Sistema listo");
  Serial.println("Emergencias iniciales: 0");
}

// =========================================================================
// LOOP (BUCLE INFINITO - SE EJECUTA CONTINUAMENTE)
// =========================================================================

void loop() {
  // Atiende cualquier petición que llegue desde el navegador web
  server.handleClient();

  // Leemos el estado físico actual del botón
  bool lectura = digitalRead(boton);

  // Si detectamos algún cambio (puede ser ruido eléctrico o una pulsación real),
  // reiniciamos el cronómetro del antirrebote
  if (lectura != ultimaLecturaCruda) {
    ultimoCambio = millis();
    ultimaLecturaCruda = lectura;
  }

  // Si la señal se mantuvo estable durante más de 50 ms, confirmamos que es un toque real
  if ((millis() - ultimoCambio) > debounce) {
    if (lectura != ultimoEstadoBotonEstable) {
      ultimoEstadoBotonEstable = lectura;

      // Actuamos únicamente en el flanco de subida (cuando se presiona el botón, no al soltarlo)
      if (lectura == BOTON_PRESIONADO) {
        // Funciona como interruptor (toggle):
        // Si estaba apagado, activa la emergencia; si ya estaba activa, la apaga.
        if (!emergenciaActiva) {
          activarEmergencia();
        } else {
          finalizarEmergencia();
        }
      }
    }
  }
}
