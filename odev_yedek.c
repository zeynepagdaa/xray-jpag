#include <stdio.h>
#include <stdlib.h>
#include <stdint.h> 
#include <string.h>



uint16_t read_u16(FILE *f, int is_little_endian) 
{
    uint8_t b[2];
    if (fread(b, 1, 2, f) != 2) return 0;
    return is_little_endian ? (b[1] << 8 | b[0]) : (b[0] << 8 | b[1]);
}


uint32_t read_u32(FILE *f, int is_little_endian)
 {
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) return 0;
    return is_little_endian ? (b[3] << 24 | b[2] << 16 | b[1] << 8 | b[0]) 
                            : (b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
}


void parse_app0(FILE *file, uint16_t segment_length) {
    
    uint16_t data_length = segment_length - 2;

    
    if (data_length < 14) { 
        fseek(file, data_length, SEEK_CUR); 
        return;
    }

    
    uint8_t identifier[5];
    fread(identifier, 1, 5, file);

    
    if (identifier[0] != 'J' || identifier[1] != 'F' || identifier[2] != 'I' || 
        identifier[3] != 'F' || identifier[4] != 0x00) 
        {
        fseek(file, data_length - 5, SEEK_CUR);
        return;
    }

    
    uint8_t version[2];
    fread(version, 1, 2, file); 

    
    uint8_t units;
    fread(&units, 1, 1, file);

    
    uint8_t density_bytes[4];
    fread(density_bytes, 1, 4, file);

    
    uint16_t x_density = (density_bytes[0] << 8) | density_bytes[1];
    uint16_t y_density = (density_bytes[2] << 8) | density_bytes[3];

    
    fseek(file, data_length - 12, SEEK_CUR);

    
    printf("\n[Basic JPEG Info]\n");
    printf("JFIF X Density    : %u\n", x_density);
    printf("JFIF Y Density    : %u\n", y_density);
    
    printf("Density Unit      : ");
    if (units == 1) printf("dots per inch\n");
    else if (units == 2) printf("dots per cm\n");
    else printf("None\n");
    printf("\n");
}

void parse_app1_exif(FILE *file, uint16_t segment_length) {
    uint16_t data_length = segment_length - 2;
    uint8_t exif_header[6];
    fread(exif_header, 1, 6, file);
    
    if (exif_header[0] != 'E' || exif_header[1] != 'x' || exif_header[2] != 'i' || exif_header[3] != 'f') {
        fseek(file, data_length - 6, SEEK_CUR);
        return;
    }

    long tiff_base_offset = ftell(file); 
    uint8_t endian[2];
    fread(endian, 1, 2, file);
    int is_little_endian = (endian[0] == 'I');
    
    read_u16(file, is_little_endian); // Magic 42 atla
    uint32_t first_ifd_offset = read_u32(file, is_little_endian);
    fseek(file, tiff_base_offset + first_ifd_offset, SEEK_SET);

    printf("\n[EXIF]\n");
    uint32_t sub_ifd_offset = 0;
    int found_make = 0, found_model = 0, found_date = 0;

    uint16_t entries = read_u16(file, is_little_endian);
    for (int i = 0; i < entries; i++) {
        uint16_t tag = read_u16(file, is_little_endian);
        uint16_t type = read_u16(file, is_little_endian);
        uint32_t count = read_u32(file, is_little_endian);
        uint32_t val = read_u32(file, is_little_endian);

        if (tag == 0x8769) sub_ifd_offset = val;

        if (type == 2 && count > 4) {
            long pos = ftell(file);
            fseek(file, tiff_base_offset + val, SEEK_SET);
            char buf[256] = {0};
            if (count < 256) fread(buf, 1, count, file);
            
            if (tag == 0x010F) { printf("Camera Make       : %s\n", buf); found_make = 1; }
            else if (tag == 0x0110) { printf("Camera Model      : %s\n", buf); found_model = 1; }
            else if (tag == 0x0132) { printf("Modify Date       : %s\n", buf); found_date = 1; }
            fseek(file, pos, SEEK_SET);
        }
    }

    if (!found_make)  printf("Camera Make       : Not Available\n");
    if (!found_model) printf("Camera Model      : Not Available\n");
    if (!found_date)  printf("Modify Date       : Not Available\n");

    // SubIFD (Çekim Tarihi)
    if (sub_ifd_offset > 0) {
        fseek(file, tiff_base_offset + sub_ifd_offset, SEEK_SET);
        uint16_t sub_entries = read_u16(file, is_little_endian);
        int found_taken = 0;
        for (int i = 0; i < sub_entries; i++) {
            uint16_t tag = read_u16(file, is_little_endian);
            uint16_t type = read_u16(file, is_little_endian);
            uint32_t count = read_u32(file, is_little_endian);
            uint32_t val = read_u32(file, is_little_endian);

            if (tag == 0x9003 && type == 2) {
                long pos = ftell(file);
                fseek(file, tiff_base_offset + val, SEEK_SET);
                char buf[256] = {0};
                fread(buf, 1, count < 256 ? count : 255, file);
                printf("Date Taken        : %s\n", buf);
                found_taken = 1;
                fseek(file, pos, SEEK_SET);
            }
        }
        if (!found_taken) printf("Date Taken        : Not Available\n");
    }

    fseek(file, tiff_base_offset + (data_length - 6), SEEK_SET);
}

void parse_com(FILE *file, uint16_t segment_length) {
    uint16_t data_length = segment_length - 2;
    printf("\n[Comment]\n");

    if (data_length <= 0) {
        printf("Text              : Not Available\n");
        return;
    }

    char *comment = (char *)malloc(data_length + 1);
    if (comment) {
        fread(comment, 1, data_length, file);
        comment[data_length] = '\0';
        printf("Text              : %s\n", comment);
        free(comment);
    } else {
        printf("Text              : Not Available\n");
    }
}


void extract_xmp_value(const char *xmp_data, const char *tag, const char *label) {
    char *tag_pos = strstr(xmp_data, tag);
    if (tag_pos != NULL) {
        tag_pos += strlen(tag); 
        
        
        if (*tag_pos == '=' && *(tag_pos + 1) == '"') {
            tag_pos += 2; 
            char *end_quote = strchr(tag_pos, '"');
            if (end_quote) {
                printf("%-18s: %.*s\n", label, (int)(end_quote - tag_pos), tag_pos);
            }
        }
        
        else if (*tag_pos == '>') {
            tag_pos += 1; 
            char *end_tag = strchr(tag_pos, '<');
            if (end_tag) {
                printf("%-18s: %.*s\n", label, (int)(end_tag - tag_pos), tag_pos);
            }
        }
    }
}


void parse_app1_xmp(FILE *file, uint16_t segment_length) {
    uint16_t data_length = segment_length - 2;
    char *xmp_data = (char *)malloc(data_length + 1);
    if (!xmp_data) { fseek(file, data_length, SEEK_CUR); return; }

    fread(xmp_data, 1, data_length, file);
    xmp_data[data_length] = '\0';
    
    
    char *xml_start = xmp_data + 29;

    printf("\n[XMP]\n");

    
    if (strstr(xml_start, "CreatorTool")) 
        extract_xmp_value(xml_start, "CreatorTool", "Creator Tool");
    else 
        printf("Creator Tool      : Not Available\n");

    if (strstr(xml_start, "MetadataDate"))
        extract_xmp_value(xml_start, "MetadataDate", "Metadata Date");
    else
        printf("Metadata Date     : Not Available\n");

    free(xmp_data);
}



int main(int argc, char *argv[]) {
    
    if (argc != 2) {
        printf("Kullanim: %s <input file>\n", argv[0]);
        return 1;
    }

    FILE *file = fopen(argv[1], "rb");
    if (!file) {
        printf("Hata: '%s' dosyasi acilamadi. Dosya yolunu kontrol edin.\n", argv[1]);
        return 1;
    }

    uint8_t byte1, byte2;
    fread(&byte1, 1, 1, file);
    fread(&byte2, 1, 1, file);

    if (byte1 != 0xFF || byte2 != 0xD8) {
        printf("Hata: Bu gecerli bir JPEG dosyasi degil! (SOI bulunamadi)\n");
        fclose(file);
        return 1;
    }

    printf("File: %s\n\n", argv[1]);
    
    
    uint8_t byte;
    
    while (fread(&byte, 1, 1, file) == 1) {
        
        if (byte == 0xFF) {
            uint8_t marker;
            if (fread(&marker, 1, 1, file) != 1) 
                break; 

            while (marker == 0xFF) {
                 if (fread(&marker, 1, 1, file) != 1) break;
            }

            if (marker == 0x00) 
                continue;

            if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
                continue; 
            }
            
            if (marker == 0xD9) {
                break;
            }

            uint8_t len_bytes[2];
            if (fread(len_bytes, 1, 2, file) != 2) 
                break;

            uint16_t segment_length = (len_bytes[0] << 8) | len_bytes[1];

            printf("Segment: 0xFF%02X | Uzunluk: %u bayt\n", marker, segment_length);

            if (marker == 0xDA) {
                break; 
            }

           
            
            if (marker == 0xE0) { 
                parse_app0(file, segment_length);
            } 
            else if (marker == 0xE1) 
            { 
                
                long current_pos = ftell(file); 
                
                char header[30] = {0};
                
                size_t read_bytes = fread(header, 1, 29, file);
                
                
                fseek(file, current_pos, SEEK_SET);

                if (read_bytes >= 6 && strncmp(header, "Exif\0\0", 6) == 0) {
                    parse_app1_exif(file, segment_length); 
                } 
                else if (read_bytes >= 28 && strncmp(header, "http://ns.adobe.com/xap/1.0/", 28) == 0) {
                    parse_app1_xmp(file, segment_length); 
                } 
                else {
                    
                    fseek(file, segment_length - 2, SEEK_CUR);
                }
            } 
            else if (marker == 0xFE) { 
                parse_com(file, segment_length);
            }
            else {
                fseek(file, segment_length - 2, SEEK_CUR);
            }
        }
    }
    
    fclose(file);
    return 0;
}
