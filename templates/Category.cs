using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
   public class Category : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        [MaxLength(100)]
        public string Name { get; set; }
        [MaxLength(1000)]
        public string Description { get; set; }
        public bool IsService { get; set; }
        public Guid ParentCategoryId { get; set; }
        public int TenantId { get; set; }
    }
}
