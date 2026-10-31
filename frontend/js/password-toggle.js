document.querySelectorAll(".password-toggle").forEach(button => {
    button.addEventListener("click", () => {
        const wrapper = button.closest(".password-wrapper");
        const input = wrapper.querySelector("input");

        const isPassword = input.type === "password";

        input.type = isPassword ? "text" : "password";

        button.setAttribute("aria-label",
            isPassword ? "Hide password" : "Show password"
        );

        button.setAttribute("aria-pressed", String(isPassword));
    });
});