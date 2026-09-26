const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

const fullName = localStorage.getItem("fullName");
const role = localStorage.getItem("userRole");

document.getElementById("welcomeMessage").textContent =
    `Welcome, ${fullName}`;

document.getElementById("userRole").textContent =
    `Role: ${role}`;


const navigation = document.getElementById("navigation");

const commonLinks = `
    <a href="#">Dashboard</a>
    <a href="#">Books</a>
    <a href="#">Notifications</a>
`;

if (role === "admin") {

    navigation.innerHTML = commonLinks + `
        <a href="#">Sales</a>
        <a href="#">Reports</a>
        <a href="#">User Management</a>
        <a href="#">Settings</a>
    `;

} else if (role === "cashier") {

    navigation.innerHTML = commonLinks + `
        <a href="#">Sales</a>
    `;

} else if (role === "storekeeper") {

    navigation.innerHTML = commonLinks + `
        <a href="#">Reports</a>
    `;
}


document.getElementById("logoutButton").addEventListener("click", function () {
    localStorage.clear();
    window.location.href = "index.html";
});