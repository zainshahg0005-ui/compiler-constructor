#include <iostream>
using namespace std;

class Shape {
private:
    int id;

public:
    void setId(int newId) {
        id = newId;
    }

    int getId() {
        return id;
    }

    int area() {
        return 0;
    }
};

class Rectangle : public Shape {
public:
    int width;
    int height;

    Rectangle(int w, int h) {
        this->width = w;
        this->height = h;
    }

    int area() {
        return width * height;
    }

    void scale(int factor) {
        width *= factor;
        height *= factor;
    }
};

int main() {
    Rectangle r(5, 3);
    r.setId(42);
    cout << "ID: " << r.getId() << endl;
    cout << "Area: " << r.area() << endl;

    r.scale(2);
    cout << "Scaled Area: " << r.area() << endl;

    // For-loop with continue & break
    int sum = 0;
    for (int i = 1; i <= 10; i++) {
        if (i % 2 == 0) {
            continue;
        }
        if (i > 7) {
            break;
        }
        sum += i;
    }
    cout << "Odd sum <= 7: " << sum << endl;
    return 0;
}
