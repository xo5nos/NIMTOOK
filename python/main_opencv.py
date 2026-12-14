import cv2

DEFAULT_PATH = "example.png"
GRAY_OUTPUT_PATH = "example_gray.png"

def load_image(path, flags=cv2.IMREAD_COLOR):
    image = cv2.imread(path, flags)
    if image is None:
        print(f"Błąd: nie można wczytać obrazu '{path}'!")
    else:
        print(f"Obraz '{path}' wczytano poprawnie.")
    return image


def count_channels(image):
    return image.shape[2] if image.ndim == 3 else 1


def show_and_wait(window_name, image):
    cv2.imshow(window_name, image)
    cv2.waitKey(0)
    cv2.destroyAllWindows()


def zadanie_1(path):
    image = load_image(path)
    if image is not None:
        show_and_wait("wczytano obraz", image)

    wrong_path = "nie_ma_takiego_pliku.png"
    wrong_image = cv2.imread(wrong_path)
    print(f"cv2.imread('{wrong_path}') zwrócił: {wrong_image}")

    try:
        cv2.imshow("bledna sciezka", wrong_image)
    except cv2.error as error:
        print(f"cv2.imshow(None) rzucił wyjątek: {str(error).strip()}")


def zadanie_2(path):
    image = load_image(path, cv2.IMREAD_COLOR)
    if image is None:
        return
    (h, w) = image.shape[:2]
    print(f"Obraz kolorowy: {w}x{h} px, shape = {image.shape}")
    print(f"Liczba kanałów: {count_channels(image)}")


def zadanie_3(path):
    image = load_image(path, cv2.IMREAD_GRAYSCALE)
    if image is None:
        return
    (h, w) = image.shape[:2]
    print(f"Obraz w skali szarości: {w}x{h} px, shape = {image.shape}")
    print(f"Liczba kanałów: {count_channels(image)}")  # shape nie ma trzeciego wymiaru -> 1 kanał


def zadanie_4(path, output_path=GRAY_OUTPUT_PATH):
    image = load_image(path, cv2.IMREAD_GRAYSCALE)
    if image is None:
        return False

    saved = cv2.imwrite(output_path, image)
    if saved:
        print(f"Zapisano obraz w skali szarości do pliku '{output_path}'.")
    else:
        print(f"Błąd: nie udało się zapisać pliku '{output_path}'!")
    return saved


def zadanie_5(path_1, path_2):
    windows = {
        ord("1"): ("obraz 1", load_image(path_1)),
        ord("2"): ("obraz 2", load_image(path_2)),
    }

    open_windows = {}
    for key, (name, image) in windows.items():
        if image is not None:
            cv2.imshow(name, image)
            open_windows[key] = name
    if not open_windows:
        return

    print("Klawisz 1 / 2 lub krzyżyk zamyka wybrane okno.")
    while open_windows:
        key = cv2.waitKey(100)
        if key in open_windows:
            cv2.destroyWindow(open_windows.pop(key))

        for window_key, name in list(open_windows.items()):
            if cv2.getWindowProperty(name, cv2.WND_PROP_VISIBLE) < 1:
                del open_windows[window_key]

    cv2.destroyAllWindows()


def zadanie_6(path, max_width=1280, max_height=720):
    image = load_image(path)
    if image is None:
        return

    (h, w) = image.shape[:2]
    scale = min(max_width / w, max_height / h)
    window_w, window_h = int(w * scale), int(h * scale)

    name = "okno dopasowane do ekranu"

    cv2.namedWindow(name, cv2.WINDOW_NORMAL)
    cv2.resizeWindow(name, window_w, window_h)
    cv2.imshow(name, image)
    print(f"Obraz: {w}x{h} px, okno: {window_w}x{window_h} px (maks. {max_width}x{max_height})")

    cv2.waitKey(0)
    cv2.destroyAllWindows()


def main():
    path = input(f"Podaj ścieżkę do obrazu (Enter = {DEFAULT_PATH}): ").strip() or DEFAULT_PATH

    print("\n--- Zadanie 1 ---")
    zadanie_1(path)

    print("\n--- Zadanie 2 ---")
    zadanie_2(path)

    print("\n--- Zadanie 3 ---")
    zadanie_3(path)

    print("\n--- Zadanie 4 ---")
    saved = zadanie_4(path)

    print("\n--- Zadanie 5 ---")
    zadanie_5(path, GRAY_OUTPUT_PATH if saved else path)

    print("\n--- Zadanie 6 ---")
    zadanie_6(path)


if __name__ == "__main__":
    main()
