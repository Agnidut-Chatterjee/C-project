void exportToCSV() {
    pthread_mutex_lock(&list_lock);
    if (head == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] No parts to export.\n");
        return;
    }

    char filename[64];
    char filepath[128];
    long ts = (long)time(NULL);
    snprintf(filename, sizeof(filename), "bom_%ld.csv", ts);
    snprintf(filepath, sizeof(filepath), "/app/data/%s", filename);

    FILE *fp = fopen(filepath, "w");
    if (fp == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] Could not open file for writing.\n");
        return;
    }

    fprintf(fp, "ID,Part Name,Revision,Status,Cost\n");
    struct Part *temp = head;
    while (temp != NULL) {
        fprintf(fp, "%d,%s,%s,%s,%.2f\n",
                temp->id, temp->name, temp->revision, temp->status, temp->cost);
        temp = temp->next;
    }

    fclose(fp);
    pthread_mutex_unlock(&list_lock);

    printf("\n[+] Exported unique file: %s\n", filename);
    printf("[+] Uploading to private S3 bucket...\n");

    char upload_cmd[256];
    snprintf(upload_cmd, sizeof(upload_cmd),
             "aws s3 cp %s s3://agnidut-plm-backups-2026/%s --quiet", filepath, filename);

    if (system(upload_cmd) == 0) {
        printf("[+] Secure HTTPS Download Link (valid 1 hour):\n\n");
        fflush(stdout);
        char presign_cmd[256];
        snprintf(presign_cmd, sizeof(presign_cmd),
                 "aws s3 presign s3://agnidut-plm-backups-2026/%s --expires-in 3600", filename);
        system(presign_cmd);
        printf("\n");
    } else {
        printf("[!] Direct EC2 Download Link:\n");
        printf("    http:%c%c35.172.24.125:8081/%s\n", '/', '/', filename);
    }
}

void *csvDownloadServer(void *arg) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(8081);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) return NULL;
    listen(server_fd, 5);

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) continue;

        char req[512] = {0};
        read(client_fd, req, sizeof(req) - 1);

        char requested_file[64] = {0};
        sscanf(req, "GET /%63s ", requested_file);

        char filepath[128] = {0};
        if (strlen(requested_file) > 0 && strstr(requested_file, "..") == NULL) {
            snprintf(filepath, sizeof(filepath), "/app/data/%s", requested_file);
        }

        FILE *fp = (strlen(filepath) > 0) ? fopen(filepath, "rb") : NULL;
        if (fp != NULL) {
            fseek(fp, 0, SEEK_END);
            long fsize = ftell(fp);
            rewind(fp);

            char *body = malloc(fsize);
            fread(body, 1, fsize, fp);
            fclose(fp);

            char header[512];
            int hlen = snprintf(header, sizeof(header),
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/csv\r\n"
                "Content-Disposition: attachment; filename=\"%s\"\r\n"
                "Content-Length: %ld\r\n"
                "Connection: close\r\n\r\n", requested_file, fsize);

            write(client_fd, header, hlen);
            write(client_fd, body, fsize);
            free(body);
        } else {
            const char *not_found =
                "HTTP/1.1 404 Not Found\r\n"
                "Content-Type: text/plain\r\n"
                "Connection: close\r\n\r\n"
                "File not found. Export your BOM first using Option 5.";
            write(client_fd, not_found, strlen(not_found));
        }
        close(client_fd);
    }
    return NULL;
}

void freeList() {
    pthread_mutex_lock(&list_lock);
    struct Part *temp;
    while (head != NULL) {
        temp = head;
        head = head->next;
        free(temp);
    }
    pthread_mutex_unlock(&list_lock);
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);

    pthread_t server_thread;
    pthread_create(&server_thread, NULL, csvDownloadServer, NULL);
    pthread_detach(server_thread);

    int choice, id;
    char name[50], rev[10], status[20];
    float cost;

    while (1) {
        printf("\n=== Mini PLM: Engineering Part & Lifecycle Tracker ===\n");
        printf("1. Add New Part\n");
        printf("2. View All Parts\n");
        printf("3. Update Part Lifecycle Status & Revision\n");
        printf("4. Sort Parts by Cost (Bubble Sort)\n");
        printf("5. Export BOM to CSV\n");
        printf("6. Exit\n");
        printf("Enter choice: ");

        if (scanf("%d", &choice) != 1) {
            printf("[!] Please enter a valid menu number (1-6).\n");
            clearInputBuffer();
            continue;
        }
        clearInputBuffer();

        switch (choice) {
            case 1:
                printf("Enter Part ID (numbers only): ");
                while (scanf("%d", &id) != 1) {
                    printf("[!] Invalid ID. Enter numbers only: ");
                    clearInputBuffer();
                }
                clearInputBuffer();

                printf("Enter Part Name: ");
                fgets(name, sizeof(name), stdin);
                name[strcspn(name, "\r\n")] = 0;

                printf("Enter Revision (e.g., v1.0): ");
                fgets(rev, sizeof(rev), stdin);
                rev[strcspn(rev, "\r\n")] = 0;

                printf("Enter Status (Design/Testing/Released): ");
                fgets(status, sizeof(status), stdin);
                status[strcspn(status, "\r\n")] = 0;

                printf("Enter Unit Cost: ");
                while (scanf("%f", &cost) != 1) {
                    printf("[!] Invalid cost. Enter a number: ");
                    clearInputBuffer();
                }
                clearInputBuffer();

                addPart(id, name, rev, status, cost);
                printf("[+] Part added successfully.\n");
                break;

            case 2:
                displayParts();
                break;

            case 3:
                printf("Enter Part ID to update: ");
                while (scanf("%d", &id) != 1) {
                    printf("[!] Invalid ID. Enter numbers only: ");
                    clearInputBuffer();
                }
                clearInputBuffer();

                printf("Enter New Status (Design/Testing/Released): ");
                fgets(status, sizeof(status), stdin);
                status[strcspn(status, "\r\n")] = 0;

                printf("Enter New Revision (e.g., v2.0): ");
                fgets(rev, sizeof(rev), stdin);
                rev[strcspn(rev, "\r\n")] = 0;

                updatePartStatus(id, status, rev);
                break;

            case 4:
                sortPartsByCost();
                displayParts();
                break;

            case 5:
                exportToCSV();
                break;

            case 6:
                freeList();
                printf("Memory freed. Exiting...\n");
                return 0;

            default:
                printf("[!] Invalid choice. Try again.\n");
        }
    }
}

