#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <time.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <inttypes.h>


typedef enum allocator_fit_mode
{
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *buffer, size_t block_size);
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate);

typedef enum allocator_block_state
{
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;

int allocator_free(allocator_context context, allocator_block *to_deallocate);
// TODO: препад нисмог в тз((9(9
// typedef void const *allocator_block_const;

static size_t get_sorted_list_allocator_meta_size()
{
    size_t size = sizeof(allocator_context) // откуда взяли память под текущий контекст
        + sizeof(void *) // указатель на начало списка свободных блоков
        + sizeof(allocate_implementation) // что же это???!?
        + sizeof(deallocate_implementation) // что же это???!? (2)
        + sizeof(allocator_fit_mode) // режим подходящего
        + sizeof(size_t); // размер доступной для выделения памяти
    return (size + sizeof(size_t) - 1) / sizeof(size_t) * sizeof(size_t);
}

// region COMMON META

// int *p = ...;
// a = *p; - read
// *p = ...; - write

static allocator_context *get_sorted_list_allocator_parent_context_addr(
    allocator_context target_manager)
{
    return (allocator_context *)target_manager;
}

static void **get_sorted_list_allocator_first_block_addr_addr(
    allocator_context target_manager)
{
    return (void **)(get_sorted_list_allocator_parent_context_addr(target_manager) + 1);
}

static allocate_implementation *get_sorted_list_allocator_allocate_impl_addr(
    allocator_context target_manager)
{
    return (allocate_implementation *)(get_sorted_list_allocator_first_block_addr_addr(target_manager) + 1);
}

static deallocate_implementation *get_sorted_list_allocator_deallocate_impl_addr(
    allocator_context target_manager)
{
    return (deallocate_implementation *)(get_sorted_list_allocator_allocate_impl_addr(target_manager) + 1);
}

static allocator_fit_mode *get_sorted_list_allocator_fit_mode_addr(allocator_context target_manager)
{
    return (allocator_fit_mode *)(get_sorted_list_allocator_deallocate_impl_addr(target_manager) + 1);
}

static size_t *get_sorted_list_allocator_full_size(allocator_context target_manager)
{
    return (size_t *)((char *)target_manager + get_sorted_list_allocator_meta_size() - sizeof(size_t));
}

// endregion

// region ANCILLARY BLOCK

static size_t get_ancillary_block_meta_size()
{
    return sizeof(size_t) // размер блока без метаданных
        + sizeof(void *); // адрес следующего блока в списке
}

static size_t *get_ancillary_block_size_addr(
    allocator_block block)
{
    return (size_t *)block;
}

static void **get_ancillary_block_next_block_addr_addr(
    allocator_block block)
{
    return (void **)(get_ancillary_block_size_addr(block) + 1);
}

// endregion

// region OCCUPIED BLOCK

static size_t get_occupied_block_meta_size()
{
    return sizeof(size_t) + sizeof(void *);
}

static size_t *get_occupied_block_size_addr(
    allocator_block block)
{
    return (size_t *)block;
}

static allocator_context *get_occupied_block_owning_allocator(
    allocator_block block)
{
    return (allocator_context *)(get_occupied_block_size_addr(block) + 1);
}

// endregion

int allocator_init(
    allocator_context init_context, // откуда выделяем
    allocator_context *to_init, // под что выделяем
    allocate_implementation allocate, // реализация выделения блока
    deallocate_implementation deallocate, // реализация освобождения блока
    size_t available_space_size, // размер инициализируемой кучи
    allocator_fit_mode initial_fit_mode) // исходный режим подходящего
{
    allocator_context allocator_placement;

    if (to_init == NULL)
    {
        return 1;
    }

    if (allocate == NULL)
    {
        return 2;
    }

    if (deallocate == NULL)
    {
        return 3;
    }

    if (available_space_size < get_ancillary_block_meta_size()
        || available_space_size > SIZE_MAX - get_sorted_list_allocator_meta_size())
    {
        return 4;
    }

    if (initial_fit_mode < 0 || initial_fit_mode > 2)
    {
        return 5;
    }

    // allocator_placement = (init_context == NULL
    //     ? malloc(available_space_size + get_sorted_list_allocator_meta_size())
    //     : (*((allocate_implementation *)(((void **)(((allocator_context *)init_context) + 1)) + 1)))(init_context, available_space_size + get_sorted_list_allocator_meta_size()));

    if ((allocator_placement = (init_context == NULL
        ? malloc(available_space_size + get_sorted_list_allocator_meta_size())
        : (*((allocate_implementation *)((char *)init_context + sizeof(allocator_context) + sizeof(void *))))(init_context, available_space_size + get_sorted_list_allocator_meta_size()))) == NULL)
    {
        return 6;
    }

    // настроить метаданные всей памяти
    *get_sorted_list_allocator_parent_context_addr(allocator_placement) = init_context;
    *get_sorted_list_allocator_first_block_addr_addr(allocator_placement) = ((char *)allocator_placement) + get_sorted_list_allocator_meta_size();
    *get_sorted_list_allocator_allocate_impl_addr(allocator_placement) = allocate;
    *get_sorted_list_allocator_deallocate_impl_addr(allocator_placement) = deallocate;
    *get_sorted_list_allocator_fit_mode_addr(allocator_placement) = initial_fit_mode;
    *get_sorted_list_allocator_full_size(allocator_placement) = available_space_size;

    // настроить метаданные единственного (пока что) свободного блока
    *get_ancillary_block_size_addr(*get_sorted_list_allocator_first_block_addr_addr(allocator_placement)) = available_space_size - get_ancillary_block_meta_size();
    *get_ancillary_block_next_block_addr_addr(*get_sorted_list_allocator_first_block_addr_addr(allocator_placement)) = NULL;

    *to_init = allocator_placement;

    return 0;
}

int allocator_deinit(
    allocator_context *to_deinit)
{
    allocator_context parent;

    if (to_deinit == NULL)
    {
        return 1;
    }

    parent = *get_sorted_list_allocator_parent_context_addr(*to_deinit);
    if (parent == NULL)
    {
        free(*to_deinit);
    }
    else
    {
        return allocator_free(parent, to_deinit);
    }

    return 0;
}

int allocator_malloc(
    allocator_context context, // откуда взять блок (если NULL, то дёргаем malloc)
    size_t block_size, // размер выделяемого блока
    allocator_block *result_target) // куда записать адрес выделенного блока
{
    if (context == NULL)
    {
        return 1;
    }

    if (result_target == NULL)
    {
        return 2;
    }

    *result_target = (*get_sorted_list_allocator_allocate_impl_addr(context))(context, block_size);

    return 0;
}

int allocator_free(
    allocator_context context,
    allocator_block *to_deallocate)
{
    if (context == NULL)
    {
        return 1;
    }

    if (to_deallocate == NULL)
    {
        return 2;
    }

    (*get_sorted_list_allocator_deallocate_impl_addr(context))(context, *to_deallocate);
    *to_deallocate = NULL;

    return 0;
}

int allocator_dump(
    allocator_context const custom_manager,
    void (*block_dump_callback)(
        allocator_context const custom_manager,
        void const *block_local_address_shift,
        size_t block_size,
        allocator_block_state block_state))
{
    allocator_block current_from_ancillary_list;
    allocator_block current_from_all_list;
    size_t current_block_size;

    if (custom_manager == NULL)
    {
        return 1;
    }

    if (block_dump_callback == NULL)
    {
        return 2;
    }

    current_from_ancillary_list = *get_sorted_list_allocator_first_block_addr_addr(custom_manager);
    char *first_block = (char *)custom_manager + get_sorted_list_allocator_meta_size();
    current_from_all_list = first_block;

    while (current_from_all_list != first_block + *get_sorted_list_allocator_full_size(custom_manager))
    {
        current_block_size = *get_ancillary_block_size_addr(current_from_all_list);
        uintptr_t offset = (uintptr_t)((char *)current_from_all_list - first_block);
        block_dump_callback(custom_manager, (void const *)offset,
            current_block_size, current_from_all_list == current_from_ancillary_list
            ? ALLOCATOR_BLOCK_STATE_ANCILLARY
            : ALLOCATOR_BLOCK_STATE_OCCUPIED);
        if (current_from_all_list == current_from_ancillary_list)
        {
            current_from_ancillary_list = *get_ancillary_block_next_block_addr_addr(current_from_ancillary_list);
        }

        current_from_all_list = (char *)current_from_all_list + get_ancillary_block_meta_size() + current_block_size;
    }

    return 0;
}

int allocator_set_fit_mode(
    allocator_context target,
    allocator_fit_mode to_set)
{
    if (target == NULL)
    {
        return 1;
    }

    if (to_set < 0 || to_set > 2)
    {
        return 5;
    }

    *get_sorted_list_allocator_fit_mode_addr(target) = to_set;

    return 0;
}

static void *allocator_sorted_list_allocate(
    void *buffer,
    size_t block_size)
{
    // static int x = 0;
    // printf("CALL ID: %d\n", x++);

    allocator_context cntxt = (allocator_context)buffer;
    void *current = *get_sorted_list_allocator_first_block_addr_addr(cntxt), *previous = NULL;
    allocator_block to_allocate_from = NULL, *previous_for_to_allocate_from = NULL;
    allocator_fit_mode fit_mode = *get_sorted_list_allocator_fit_mode_addr(cntxt);
    void *after_cut_block;

    while (current != NULL)
    {
        if (*get_ancillary_block_size_addr(current) >= block_size)
        {
            if (fit_mode == ALLOCATOR_FIT_MODE_FIRST
                || (fit_mode == ALLOCATOR_FIT_MODE_BEST && (to_allocate_from == NULL || *get_ancillary_block_size_addr(current) < *get_ancillary_block_size_addr(to_allocate_from)))
                || (fit_mode == ALLOCATOR_FIT_MODE_WORST && (to_allocate_from == NULL || *get_ancillary_block_size_addr(current) > *get_ancillary_block_size_addr(to_allocate_from))))
            {
                to_allocate_from = current;
                previous_for_to_allocate_from = previous;

                if (fit_mode == ALLOCATOR_FIT_MODE_FIRST)
                {
                    break;
                }
            }
        }

        previous = current;
        current = *get_ancillary_block_next_block_addr_addr(current);
    }

    if (to_allocate_from == NULL)
    {
        return NULL;
    }

    // После строки заголовок следующего блока должен оставаться выровненным.
    size_t padding = (sizeof(size_t) - block_size % sizeof(size_t)) % sizeof(size_t);
    if (*get_ancillary_block_size_addr(to_allocate_from) - block_size < get_ancillary_block_meta_size() + padding)
    {
        block_size = *get_ancillary_block_size_addr(to_allocate_from);
    }
    else
    {
        block_size += padding;
    }

    if (block_size == *get_ancillary_block_size_addr(to_allocate_from))
    {
        // занимаем выделяемый блок полностью
        *(previous_for_to_allocate_from == NULL
            ? get_sorted_list_allocator_first_block_addr_addr(cntxt)
            : get_ancillary_block_next_block_addr_addr(previous_for_to_allocate_from)) = *get_ancillary_block_next_block_addr_addr(to_allocate_from);
    }
    else
    {
        after_cut_block = (char *)to_allocate_from + get_occupied_block_meta_size() + block_size;
        *get_ancillary_block_size_addr(after_cut_block) = *get_ancillary_block_size_addr(to_allocate_from) - get_ancillary_block_meta_size() - block_size;
        *get_ancillary_block_next_block_addr_addr(after_cut_block) = *get_ancillary_block_next_block_addr_addr(to_allocate_from);

        *(previous_for_to_allocate_from == NULL
            ? get_sorted_list_allocator_first_block_addr_addr(cntxt)
            : get_ancillary_block_next_block_addr_addr(previous_for_to_allocate_from)) = after_cut_block;
    }
    
    *get_occupied_block_size_addr(to_allocate_from) = block_size;
    *get_occupied_block_owning_allocator(to_allocate_from) = cntxt;

    return (void *)((char *)to_allocate_from + get_occupied_block_meta_size());
}

static void allocator_sorted_list_deallocate(
    void *buffer,
    void *to_deallocate)
{
    allocator_context cntxt;
    allocator_block blck;
    allocator_block current, previous = NULL;

    if (buffer == NULL || to_deallocate == NULL)
    {
        return;
    }

    cntxt = (allocator_context)buffer;
    blck = (allocator_block)to_deallocate;

    uintptr_t start = (uintptr_t)cntxt + get_sorted_list_allocator_meta_size();
    uintptr_t address = (uintptr_t)to_deallocate;
    if (address < start + get_occupied_block_meta_size()
        || address >= start + *get_sorted_list_allocator_full_size(cntxt))
    {
        return;
    }

    blck = (void *)((char *)blck - get_occupied_block_meta_size());
    current = *get_sorted_list_allocator_first_block_addr_addr(cntxt);
    
    if (*get_occupied_block_owning_allocator(blck) != cntxt)
    {
        return;
    }

    while (current != NULL)
    {
        if (current > blck)
        {
            break;
        }

        previous = current;
        current = *get_ancillary_block_next_block_addr_addr(current);
    }

    // обработка свободного блока справа
    if (current == NULL)
    {
        // свободного блока справа нет
        *get_ancillary_block_next_block_addr_addr(blck) = NULL;
    }
    else
    {
        if ((char *)blck + get_occupied_block_meta_size() + *get_occupied_block_size_addr(blck) == current)
        {
            // освобождаемый блок и свободный блок справа находятся рядом
            // нужно слить в один свободный

            *get_ancillary_block_next_block_addr_addr(blck) = *get_ancillary_block_next_block_addr_addr(current);
            *get_ancillary_block_size_addr(blck) += (*get_ancillary_block_size_addr(current) + get_ancillary_block_meta_size());
        }
        else
        {
            // освобождаемый блок и свободный блок справа не находятся рядом
            // нужно перебросить указатель на следующий блок

            *get_ancillary_block_next_block_addr_addr(blck) = current;
        }
    }

    if (previous == NULL)
    {
        *get_sorted_list_allocator_first_block_addr_addr(cntxt) = blck;
    }
    else
    {
        if ((char *)previous + get_ancillary_block_meta_size() + *get_ancillary_block_size_addr(previous) == blck)
        {
            // свободный блок слева и освобождаемый блок находятся рядом
            // нужно слить в один свободный

            *get_ancillary_block_next_block_addr_addr(previous) = *get_ancillary_block_next_block_addr_addr(blck);
            *get_ancillary_block_size_addr(previous) += (*get_ancillary_block_size_addr(blck) + get_ancillary_block_meta_size());
        }
        else
        {
            // свободный блок слева и освобождаемый блок не находятся рядом
            // нужно перебросить указатель на следующий блок

            *get_ancillary_block_next_block_addr_addr(previous) = blck;
        }
    }
}

void block_dump_callback_demo(
    allocator_context const custom_manager,
    void const *block_local_address_shift,
    size_t block_size,
    allocator_block_state block_state)
{
    (void)custom_manager;
    (void)block_state;
    printf("[0x%" PRIxPTR "|%zu]\n", (uintptr_t)block_local_address_shift, block_size);
}

#define MAX_BLOCKS_COUNT (100)
#define MIN_BLOCK_SIZE (8)
#define MAX_BLOCK_SIZE (67)

int macro_brackets_demo()
{
#define MUL(x, y) (x)*(y)

    printf("%d", MUL(1+2,3+4));
    return 0;
}

// region LABA

typedef struct Person Person;
struct Person
{
    unsigned int id;
    char name[11];
    char surname[16];
    char birthday[11];
};

typedef struct DynamicArray DynamicArray;
struct DynamicArray
{
    Person * buffer;
    size_t capacity;
    size_t size;
    allocator_context context;
};

int dynamic_array_init(DynamicArray *array, allocator_context context, size_t initial_capacity)
{
    if(array == NULL) return 2;
    if(context == NULL) return 3;
    allocator_block new_block;
    int err = allocator_malloc(context, sizeof(Person)*initial_capacity,&new_block);
    if (err!=0) return err;
    if(new_block == NULL) return 4;
    array->buffer = new_block;
    array->capacity = initial_capacity;
    array->size = 0;
    array->context = context;
    return 0;
}

int dynamic_array_resize(DynamicArray*array)
{
    if(array == NULL) return 2;
    if(array->context == NULL) return 3;
    allocator_block new_block;
    size_t new_capacity = array->capacity>0 ? array->capacity*2 : 2;
    int err = allocator_malloc(array->context, sizeof(Person)*(new_capacity),&new_block);
    if (err!=0) return err;
    if (new_block == NULL) return 4;
    memcpy(new_block,array->buffer, sizeof(Person)*(array->size));
    allocator_block old_block = array->buffer;
    err = allocator_free(array->context, &old_block);
    if (err!=0) return err;
    array->capacity = new_capacity;
    array->buffer = new_block;
    return 0;
}

int compare_birthday(const Person *first, const Person *second)
{
    const char *f = first->birthday, *s = second->birthday;
    int y = strcmp(f+6, s+6);
    if (y != 0) return y;
    int m = strcmp(f+3, s+3);
    if (m != 0) return m;
    int d = strcmp(f, s);
    return d;
}

int dynamic_array_add(DynamicArray *array, const Person *person)
{
    if (array == NULL || person == NULL) return 2;

    Person value = *person;
    if (array->size == array->capacity)
    {
        int err = dynamic_array_resize(array);
        if (err != 0) return err;
    }

    size_t i = 0;
    while (i < array->size && compare_birthday(&value, &array->buffer[i]) >= 0)
    {
        i++;
    }
    if (i < array->size)
    {
        memmove(array->buffer + i + 1, array->buffer + i, (array->size - i) * sizeof(Person));
    }
    array->buffer[i] = value;
    array->size++;
    return 0;
}

int dynamic_array_remove(DynamicArray *array, unsigned int id)
{
    if (array == NULL) return 2;

    size_t kept = 0;
    for (size_t i = 0; i < array->size; i++)
    {
        if (array->buffer[i].id != id)
        {
            if (kept != i) array->buffer[kept] = array->buffer[i];
            kept++;
        }
    }
    array->size = kept;
    return 0;
}

static void dynamic_array_print(const Person *person)
{
    printf("id: %u\tname: %s\tsurname: %s\tbirthday: %s\n", person->id, person->name, person->surname, person->birthday);
}

int dynamic_array_print_all(const DynamicArray *array)
{
    if (array == NULL) return 2;

    for (size_t i = 0; i < array->size; i++)
    {
        dynamic_array_print(&array->buffer[i]);
    }
    return 0;
}

int dynamic_array_deinit(DynamicArray *array)
{
    if (array == NULL) return 2;

    allocator_block block = array->buffer;
    int err = allocator_free(array->context, &block);
    if (err != 0) return err;
    *array = (DynamicArray){0};
    return 0;
}

int execute_commands_from_file(DynamicArray *array, const char *file_name)
{
    if (array == NULL) return 2;
    
    FILE *file = fopen(file_name, "r");
    if (file == NULL) return 3;

    char command[7];
    while (fscanf(file, "%6s", command) == 1)
    {
        if (strcmp(command, "add")==0)
        {
            Person new_person;
            if (fscanf(file, "%u %10s %15s %10s", &new_person.id, new_person.name,
                       new_person.surname, new_person.birthday) != 4)
            {
                fclose(file);
                return 1;
            }
            int err = dynamic_array_add(array, &new_person);
            if (err!=0) 
            {
                fclose(file);
                return err;
            }
        }
        else if(strcmp(command, "remove")==0)
        {
            unsigned int id;
            if (fscanf(file, "%u", &id) != 1)
            {
                fclose(file);
                return 1;
            }
            dynamic_array_remove(array, id);
        }
    }
    if (ferror(file))
    {
        fclose(file);
        return 1;
    }
    fclose(file);
    return 0;
}

static int allocate_prime_numbers(allocator_block *primes_block, unsigned int count, allocator_context cntxt)
{
    int err = allocator_malloc(cntxt, sizeof(int)*count, primes_block);
    if (err != 0) return err;
    if (*primes_block == NULL) return 4;

    int *primes = *primes_block;
    int i = 2;
    unsigned int prime_count = 0;
    while(prime_count<count)
    {
        int flag = 0;
        for (unsigned int j = 0; j < prime_count; j++)
        {
            if(i%primes[j]==0)
            {
                flag = 1;
                break;
            }
        }
        if(flag == 0)
        {
            primes[prime_count++] = i;
        }

        i++;
    }
    return 0;
}

// endregion

int main(int argc, char *argv[])
{

    if(argc != 4)
    {
        printf("You must enter SIZE, MODE and FILENAME");
        return 2;
    }

    allocator_fit_mode mode;
    if (strcmp(argv[2], "first") == 0)
        mode = ALLOCATOR_FIT_MODE_FIRST;
    else if(strcmp(argv[2], "best") == 0)
        mode = ALLOCATOR_FIT_MODE_BEST;
    else if(strcmp(argv[2], "worst") == 0)
        mode = ALLOCATOR_FIT_MODE_WORST;
    else
    {
        puts("Unknown MODE");
        return 2;
    }
    char *end;

    errno = 0;
    unsigned long value = strtoul(argv[1], &end, 10);

    if (argv[1][0] < '0' || argv[1][0] > '9' ||
        end == argv[1] || *end != '\0' ||
        errno == ERANGE || value == 0 || value > SIZE_MAX)
    {
        puts("Invalid size");
        return 2;
    }

    size_t size = value;
    
    const char *filename = argv[3];

    allocator_context cntxt;
    

    int err = allocator_init(NULL, &cntxt, allocator_sorted_list_allocate, allocator_sorted_list_deallocate, size, mode);
    if (err != 0) return err;

    allocator_block string_block;
    err = allocator_malloc(cntxt, sizeof("It works!"), &string_block);
    if (err != 0 || string_block == NULL)
    {
        allocator_deinit(&cntxt);
        return err != 0 ? err : 4;
    }
    strcpy(string_block, "It works!");

    allocator_block primes_block;
    err = allocate_prime_numbers(&primes_block, 25, cntxt);
    if (err != 0)
    {
        allocator_free(cntxt, &string_block);
        allocator_deinit(&cntxt);
        return err;
    }

    DynamicArray array;
    err = dynamic_array_init(&array, cntxt, 8);
    if (err == 0)
    {
        err = execute_commands_from_file(&array, filename);
        if (err == 0) err = dynamic_array_print_all(&array);

        if (err == 0) err = allocator_dump(cntxt, block_dump_callback_demo);
        
        int deinit_err = dynamic_array_deinit(&array);
        if (err == 0) err = deinit_err;
    }

    allocator_free(cntxt, &primes_block);
    allocator_free(cntxt, &string_block);
    allocator_deinit(&cntxt);
    if (err != 0) return err;
    
    return 0;
}
