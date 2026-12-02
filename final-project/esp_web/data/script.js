const compassSlider = document.getElementById('compassSlider'); // Get the compass slider element from the HTML page


// Check if the compassSlider element exists and reset it to 0
if (compassSlider) {
	const middleValue = 0;
	compassSlider.value = middleValue;	// Set slider to the middle position (0 degrees)
	updateCompass(middleValue);			// Set the compass value to initial value of 0
}


// Function to update the compass display (show the current compass position)
function updateCompass(pos) {
	document.getElementById('compassValue').innerText = `${pos}°`;// Update the text value for compassValue when value is changing on page element with the current position and add "°" for degrees
}


// Function to send the current compass value to the server
function sendCompassValue(pos) {
	fetch(`/compass?value=${pos}`);		// Send the compass value to the server using a fetch request
	console.log("Compass value", pos);	// Log the compass value to the console for debugging
}


// Functions for moving the motor forward and backward with specific distances
function forwards10() { move('forwards', 10); } 		// Calling move function with separated parameters
function forwards50() { move('forwards', 50); }		// Calling move function with separated parameters
function backwards10() { move('backwards', 10); }		// Calling move function with separated parameters
function backwards50() { move('backwards', 50); }	// Calling move function with separated parameters


// This is a general-purpose function that can handle different combinations of direction and distance
function move(dir, dis) {
	fetch(`/${dir}${dis}`);			// Sends a request to the server with a URL constructed from the received direction and distance (e.g., /forwards10)
	console.log("Drive", dir, dis);	// Log the movement command to the console for debugging
}


// Exercise 3: Find North button. Fetching "/findnorth" tells the ESP to print
// "find:North" on its Serial line, which the Arduino Mega picks up and uses
// to turn the car to face North once.
function findNorth() {
	fetch('/findnorth');				// Sends a request to the ESP's new /findnorth route
	console.log("Find North requested");	// Log it to the console for debugging
}

// Find East, South and West buttons. Like findNorth(): the ESP prints "find:<direction>"
// on its Serial line, and the Mega turns the car to that compass direction once.
function findEast() {
	fetch('/findeast'); // Sends a request to the ESP's new /findeast route
	console.log("Find East requested"); // Log it to the console for debugging
}

function findSouth() {
	fetch('/findsouth'); // Sends a request to the ESP's new /findsouth route
	console.log("Find South requested"); // Log it to the console for debugging
}

function findWest() {
	fetch('/findwest'); // Sends a request to the ESP's new /findwest route
	console.log("Find West requested"); // Log it to the console for debugging
}

function calibrateCompass(){
	if (!confirm("Is the car stopped and facing the reference North?"))
		return; //cancel: do nothing

	fetch('/calibrate');				// Sends a request to the ESP's new /calibrate route
	console.log("Calibrate Compass requested");	// Log it to the console for debugging
}


// Speed box. Checks the value first and only sends it to the car when it is valid.
// These limits must match MIN_SPEED_PWM and MAX_SPEED_PWM on the Mega.
const MIN_SPEED = 100;
const MAX_SPEED = 255;

function setSpeed() {
	const input = document.getElementById('speedInput');
	const warning = document.getElementById('speedWarning');
	const text = input.value.trim();				// Remove spaces around the text

	// A valid speed is digits only, so "abc", "12x", "1.5", "-5" and an empty box all fail
	const isWholeNumber = /^[0-9]+$/.test(text);
	const speed = Number(text);

	if (!isWholeNumber || speed < MIN_SPEED || speed > MAX_SPEED) {
		input.classList.add('invalid');				// Red outline (see style.css)
		warning.textContent = `⚠ ${MIN_SPEED}-${MAX_SPEED}`;	// Warning symbol and the allowed range
		return;									// Do not send anything
	}

	input.classList.remove('invalid');				// Clear any earlier warning
	warning.textContent = '';
	fetch(`/speed?value=${speed}`);				// Send the speed to the ESP
	console.log("Speed", speed);					// Log it to the console for debugging
}