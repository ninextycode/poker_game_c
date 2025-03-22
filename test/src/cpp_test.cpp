#include <iostream>
#include <array>
#include <optional>
#include <string>

// A class without a default constructor
class NonDefaultConstructible {
private:
    std::string name;
    int value;

public:
    // No default constructor
    NonDefaultConstructible(const std::string& n, int v) : name(n), value(v) {
        std::cout << "Constructing NonDefaultConstructible: " << name << " with value " << value << std::endl;
    }

    // Copy constructor
    NonDefaultConstructible(const NonDefaultConstructible& other) : name(other.name), value(other.value) {
        std::cout << "Copy constructing NonDefaultConstructible: " << name << std::endl;
    }

    // Move constructor
    NonDefaultConstructible(NonDefaultConstructible&& other) noexcept : 
        name(std::move(other.name)), value(other.value) {
        std::cout << "Move constructing NonDefaultConstructible: " << name << std::endl;
    }

    // Destructor
    ~NonDefaultConstructible() {
        std::cout << "Destroying NonDefaultConstructible: " << name << std::endl;
    }

    void display() const {
        std::cout << "Name: " << name << ", Value: " << value << std::endl;
    }
};

// Structure using array of optionals to handle objects without default constructors
struct StructWithOptionals {
    std::array<std::optional<NonDefaultConstructible>, 3> elements;

    void initElement(size_t index, const std::string& name, int value) {
        if (index < elements.size()) {
            elements[index].emplace(name, value);
        }
    }

    void displayAll() const {
        for (size_t i = 0; i < elements.size(); ++i) {
            std::cout << "Element " << i << ": ";
            if (elements[i].has_value()) {
                elements[i]->display();
            } else {
                std::cout << "Not initialized" << std::endl;
            }
        }
    }
};

int main() {
    std::cout << "=== Demonstrating arrays and optional structures ===" << std::endl;

    // Create our structure with array of optionals
    StructWithOptionals container;
    std::cout << "\n--- Initial state ---" << std::endl;
    container.displayAll();

    // Initialize some elements
    std::cout << "\n--- Initializing some elements ---" << std::endl;
    container.initElement(0, "First", 100);
    container.initElement(2, "Third", 300);

    std::cout << "\n--- After initialization ---" << std::endl;
    container.displayAll();

    // Modify an existing element
    std::cout << "\n--- Replacing an element ---" << std::endl;
    container.elements[0].emplace("First-Updated", 150);
    
    // Initialize the remaining element
    std::cout << "\n--- Adding the missing element ---" << std::endl;
    container.initElement(1, "Second", 200);

    std::cout << "\n--- Final state ---" << std::endl;
    container.displayAll();

    std::cout << "\n--- Program ending, all objects will be destroyed ---" << std::endl;


    
    return 0;
}